#!/bin/bash
# Tries the collector's image: it runs, gets healthy, pairs with the collector of another container,
# takes its event, stops cleanly and comes back as the same collector. It makes a network, a volume and
# containers of its own and removes only those. Needs Docker and curl.
#
#   bash packaging/linux/check-container.sh <image> <folder with the archives>

set -uo pipefail
[ $# = 2 ] || { echo "usage: check-container.sh <image> <folder with the archives>" >&2; exit 2; }
image=$1
archives=$(cd "$2" && { pwd -W 2> /dev/null || pwd; }) || exit 2
export MSYS_NO_PATHCONV=1
name=highraven-check-$$
failures=0

# shellcheck disable=SC2329 # for the trap
clean_up() {
    docker rm -f "$name" "$name-other" > /dev/null 2>&1
    docker volume rm "$name" > /dev/null 2>&1
    docker network rm "$name" > /dev/null 2>&1
}
trap clean_up EXIT

is() { # <what> <is> <should be>
    if [ "$2" = "$3" ]; then
        echo "ok      $1"
    else
        echo "FAILED  $1: \"$2\", not \"$3\""
        failures=$((failures + 1))
    fi
}
until_is() { # <what> <should be> <command>..., for 60 s at most
    local what=$1 wanted=$2 said=
    shift 2
    for _ in $(seq 120); do
        said=$("$@" 2>&1)
        [ "$said" = "$wanted" ] && break
        sleep 0.5
    done
    is "$what" "$said" "$wanted"
}
# shellcheck disable=SC2329 # for until_is
health() { docker inspect -f '{{.State.Health.Status}}' "$name"; }
key() { docker exec "$name" sha256sum /data/.highraven/collector/identity.pem; }
sessions() { docker exec "$name" highraven-collector status | sed -n 's/ sessions:.*//p'; }
in_other() {
    docker exec -i --user tester -e HOME=/home/tester -e LANG=C.UTF-8 "$name-other" "$@"
}

docker network create "$name" > /dev/null && docker volume create "$name" > /dev/null || exit 1
docker run -d --name "$name" --hostname home --network "$name" -p 127.0.0.1::47611 \
    -v "$name:/data" "$image" > /dev/null || exit 1
until_is "it gets healthy" healthy health
is "not root" "$(docker exec "$name" id -u)" 1000
port=$(docker port "$name" 47611/tcp | sed 's/.*://')
answer=$(curl -sk --noproxy '*' "https://127.0.0.1:$port/healthz")
case $answer in
*'"highraven-collector"'*) is "/healthz from outside" ok ok ;;
*) is "/healthz from outside" "$answer" "a collector" ;;
esac
first_key=$(key)

# A server with agents, whose collector only sends. The proxy variables only when they are set here, and only for
# the packages.
docker run -d --init --name "$name-other" --hostname server --network "$name" \
    -v "$archives:/archives:ro" debian:13-slim sleep infinity > /dev/null || exit 1
docker exec -e http_proxy "$name-other" sh -c 'apt-get -qq update &&
    apt-get -qq install -y --no-install-recommends libdbus-1-3 libgssapi-krb5-2 libssl3 &&
    useradd -m tester' > /dev/null 2>&1
is "the other computer is ready" $? 0
in_other sh -c 'tar -xzf /archives/highraven-collector-[0-9]*-linux-x86_64.tar.gz -C ~ &&
    sh ~/highraven-collector/install.sh' > /dev/null
collector=/home/tester/highraven-collector/highraven-collector
in_other $collector role off > /dev/null
in_other $collector start > /dev/null
echo y | timeout 60 docker exec -i "$name" highraven-collector pair > /dev/null 2>&1 &
pairing=$!
until_is "open for pairing" 1 \
    sh -c "docker exec $name highraven-collector status | grep -c 'open for pairing'"
echo y | in_other $collector connect "$name" > /dev/null 2>&1
is "the other one connects at its address" $? 0
wait $pairing
is "and the collector says so too" $? 0
echo '{"hook_event_name":"UserPromptSubmit","session_id":"check","cwd":"/","prompt":"x"}' |
    in_other /home/tester/highraven-collector/highraven-hook --agent claude
until_is "an event arrives" 1 sessions

started=$SECONDS
docker stop "$name" > /dev/null
is "stops before Docker loses patience" "$((SECONDS - started < 9))" 1
is "with exit code 0" "$(docker inspect -f '{{.State.ExitCode}}' "$name")" 0
is "leaves no -wal file" \
    "$(docker run --rm --entrypoint find -v "$name:/data" "$image" /data -name '*-wal')" ""

# As an upgrade does it: another container with the same volume.
docker rm "$name" > /dev/null
docker run -d --name "$name" --hostname home --network "$name" -v "$name:/data" "$image" > /dev/null
until_is "healthy again" healthy health
is "the same collector" "$(key)" "$first_key"
is "with its sessions" "$(sessions)" 1
# shellcheck disable=SC2329 # for until_is
followed() { in_other "$collector" status | grep -c 'reached, followed'; }
until_is "and the other one comes back to it" 1 followed

[ $failures = 0 ] && echo "all well"
exit $((failures > 0))
