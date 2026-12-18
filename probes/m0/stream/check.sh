#!/usr/bin/env bash
# M0 live stream checks, in containers of their own. Needs docker and the image highraven-m0-stream.
#   check.sh short          the key, a slow client, a client that vanishes, SIGTERM
#   check.sh long <hours>   several clients, some closing, one quiet, one cut off every ten minutes
set -u
export MSYS_NO_PATHCONV=1
img=highraven-m0-stream
up() { # up <name> <server options>: a network, a key made inside the container, and the server
  local n=$1; shift
  docker network create "$n" >/dev/null
  docker run -d --name "$n-server" --network "$n" --network-alias server --entrypoint sh $img -c '
    cd /tmp && openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 3650 -subj /CN=highraven -keyout k.pem -out c.pem 2>/dev/null
    openssl x509 -in c.pem -pubkey -noout | openssl pkey -pubin -outform der | sha256sum | cut -c1-64 > fp
    exec /app/m0-stream --cert c.pem --key k.pem "$@"' sh "$@" >/dev/null
  until docker logs "$n-server" 2>&1 | grep -q listening; do sleep 0.2; done
  fp=$(docker exec "$n-server" cat /tmp/fp)
}
client() { # client <network> <name> <path> <fingerprint> <options>
  local n=$1 c=$2 path=$3 f=$4; shift 4
  docker run -d --name "$n-$c" --network "$n" --entrypoint /app/m0-client $img --url "https://server:47641$path" --fingerprint "$f" "$@" >/dev/null
}
down() { docker rm -f $(docker ps -aq --filter "name=^$1-") >/dev/null; docker network rm "$1" >/dev/null; }
wait_log() { # wait_log <container> <text> <seconds>
  local end=$((SECONDS + $3))
  until docker logs "$1" 2>&1 | grep -q "$2"; do [ $SECONDS -ge $end ] && return 1; sleep 0.5; done
}

key() {
  up m0key --every-ms 500; client m0key good /stream "$fp" --every 2; client m0key bad /stream "${fp//[0-9]/0}" --every 2
  wait_log m0key-bad 'refused=[2-9]' 30; wait_log m0key-good 'events=[1-9][0-9]' 30
  echo "KEY right: $(docker logs m0key-good | tail -1)"; echo "KEY wrong: $(docker logs m0key-bad | tail -1)"; down m0key
}
slow() { # stops reading, its system still acknowledges: the buffers fill
  up m0slow --every-ms 250 --bytes 200000; client m0slow ok /stream "$fp" --every 5 --clients 3; client m0slow frozen /stream "$fp"
  wait_log m0slow-server 'client 4 connected' 30; docker pause m0slow-frozen >/dev/null; echo "SLOW frozen at $(date -u +%T)"
  wait_log m0slow-server 'took nothing' 90 || echo "SLOW never dropped"
  docker logs m0slow-server | grep -E 'took nothing|left' | sed 's/^/SLOW /'; echo "SLOW others: $(docker logs m0slow-ok | tail -1)"
  docker unpause m0slow-frozen >/dev/null; down m0slow
}
vanish() { # vanish <net timeout> <seconds to wait>: the network goes, nothing is closed
  local n=m0van$1; up $n --every-ms 2000 --net-timeout "$1"; client $n ok /stream "$fp" --every 5; wait_log $n-server 'client 1 connected' 20
  client $n gone /stream "$fp"; wait_log $n-server 'client 2 connected' 20
  docker network disconnect $n $n-gone; local t=$SECONDS
  if wait_log $n-server 'client 2 \(left\|took\)' "$2"; then echo "VANISH net-timeout=$1: noticed after $((SECONDS - t)) s"; else echo "VANISH net-timeout=$1: not noticed in $2 s"; fi
  docker logs $n-server | grep -E 'client 2' | sed 's/^/VANISH /'; down $n
}
term() {
  up m0term; client m0term c /stream "$fp" --clients 5; wait_log m0term-server ', 5 now' 30
  local t=$(date +%s%N); docker stop -t 30 m0term-server >/dev/null
  echo "TERM exit code $(docker inspect -f '{{.State.ExitCode}}' m0term-server) after $((($(date +%s%N) - t) / 1000000)) ms"; docker logs m0term-server | tail -2 | sed 's/^/TERM /'; down m0term
}
case ${1:-} in
short) key & slow & vanish 30 120 & vanish 0 1500 & term & wait ;;
long)
  up m0long --net-timeout 30
  client m0long steady /stream "$fp" --clients 6; client m0long churn /stream "$fp" --clients 3 --churn 2
  client m0long quiet '/stream?quiet=1' "$fp"; client m0long cut /stream "$fp" --clients 2
  end=$((SECONDS + $2 * 3600))
  while [ $SECONDS -lt $end ]; do
    sleep 600; docker network disconnect m0long m0long-cut; sleep 90; docker network connect m0long m0long-cut
  done
  sleep 120
  for c in server steady churn quiet cut; do echo "LONG $c: $(docker logs m0long-$c | grep -E 'status|connects' | tail -1)"; done
  docker logs m0long-server | grep status | awk 'NR%15==1' | sed 's/^/LONG /'
  docker stop -t 30 m0long-server >/dev/null; echo "LONG exit code $(docker inspect -f '{{.State.ExitCode}}' m0long-server)"; down m0long ;;
esac
