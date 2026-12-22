# Sourced by sign.sh and check.sh: `build_tools` is the folder of the newest build tools of the SDK,
# and `java` a Java to run their programs with, whose scripts are not the same on every system.

fail() {
    echo "${GITHUB_ACTIONS:+::error::}$*" >&2
    exit 1
}

build_tools=$(printf '%s\n' "${ANDROID_HOME:?the folder of the Android SDK}"/build-tools/[0-9]* | sort -V | tail -n 1)
[ -f "$build_tools/lib/apksigner.jar" ] || fail "No build tools in $ANDROID_HOME"
java=${JAVA_HOME:+$JAVA_HOME/bin/}java
