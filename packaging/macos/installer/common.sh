# shellcheck shell=sh
# shellcheck disable=SC2034 # used by the scripts that read this
# For the scripts of the installer, which run as root. Reporter, the collector and the window belong
# to the user who is signed in, so what is about them runs as that user. Nothing here may fail the
# installation: the apps are there without it.

APPS=/Applications
# What is to run when all is in place, a name on each line.
TO_START="/Library/Application Support/High Raven/to-start"

USER_NAME=$(stat -f %Su /dev/console 2> /dev/null || true)
USER_ID=$(id -u "$USER_NAME" 2> /dev/null || true)

# With nobody signed in, as in an installation over SSH, the console belongs to root.
has_user() { [ -n "$USER_ID" ] && [ "$USER_ID" != 0 ]; }

# Without the installer's TMPDIR: a command finds the running program by a socket in the user's own.
as_user() { launchctl asuser "$USER_ID" sudo -u "$USER_NAME" -H env -u TMPDIR "$@"; }

# The user's home folder, where the entries at sign-in are.
user_home() {
    dscl . -read "/Users/$USER_NAME" NFSHomeDirectory 2> /dev/null | sed 's/^NFSHomeDirectory: *//'
}

# The programs of an app, by the path that they were started with, or those whose name begins so. A
# test copy is elsewhere.
is_running() { # <app without .app> [<beginning of the program's name>]
    pgrep -u "$USER_ID" -f "^$1\\.app/Contents/MacOS/${2:-highraven}" > /dev/null
}

name_of() { # <reporter | collector | ui>: collector is the collector's own app of 0.4.0
    case $1 in
    reporter) echo "High Raven Reporter" ;;
    collector) echo "High Raven Collector" ;;
    ui) echo "High Raven" ;;
    esac
}
