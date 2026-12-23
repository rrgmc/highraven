# Sourced by the scripts beside it: works out what Xcode needs from VERSION, the version of a release's
# tag, such as 1.2.3 or 1.2.3-rc.1. Without it, 0.0.0. Sets the array version_settings.

VERSION=${VERSION:-0.0.0}
if ! [[ $VERSION =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(-[0-9A-Za-z.-]+)?$ ]]; then
    echo "$VERSION is no version, such as 1.2.3 or 1.2.3-rc.1" >&2
    exit 1
fi
# As the version code in mobile/android/app/build.gradle.kts: a prerelease has that of its version.
if ((BASH_REMATCH[2] > 99 || BASH_REMATCH[3] > 99)); then
    echo "$VERSION would get the build number of another version" >&2
    exit 1
fi
version_code=$((BASH_REMATCH[1] * 10000 + BASH_REMATCH[2] * 100 + BASH_REMATCH[3]))
version_settings=(
    "APP_VERSION=$VERSION"
    "MARKETING_VERSION=${VERSION%%-*}"
    # At least 1, which 0.0.0 would not give.
    "CURRENT_PROJECT_VERSION=$((version_code > 0 ? version_code : 1))"
)
