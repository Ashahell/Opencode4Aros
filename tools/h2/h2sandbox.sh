# h2sandbox.sh - the bubblewrap sandbox shared by h2dispatch.sh and h2learn.sh (sourced, POSIX sh).
#
#   sandbox [bwrap options...] COMMAND...
#
# Needs R (the one writable directory), WS (the working directory, inside R), SRV (the private
# OpenCode state, inside R), OPENCODE and BWRAP. The whole filesystem is read-only except R,
# /tmp is private, the credential stores (OpenCode's own, gh, ssh, gpg, git-credentials) and the
# user's runtime sockets and the system bus are hidden (systemd-run --user would start a process
# outside), and the environment is cleared (PATH, HOME, LANG kept). H2_HIDE lists more
# directories to hide (each becomes an empty tmpfs), e.g. a repository whose later commits a
# benchmark task must not see.
sandbox() {
    m=
    for d in "$HOME/.config/opencode" "$HOME/.local/share/opencode" "$HOME/.local/state/opencode" \
             "$HOME/.config/ai.opencode.desktop" "$HOME/.config/gh" "$HOME/.ssh" "$HOME/.gnupg"; do
        [ -d "$d" ] && m="$m --tmpfs $d"
    done
    for f in "$HOME/.git-credentials" "$HOME/.netrc"; do [ -f "$f" ] && m="$m --ro-bind /dev/null $f"; done
    # the session and system buses: through them systemd-run (or any D-Bus service) starts a
    # process outside the sandbox, so they go too, with the rest of the user's runtime sockets
    [ -d "/run/user/$(id -u)" ] && m="$m --tmpfs /run/user/$(id -u)"
    [ -S /run/dbus/system_bus_socket ] && m="$m --ro-bind /dev/null /run/dbus/system_bus_socket"
    for d in ${H2_HIDE:-}; do [ -d "$d" ] && m="$m --tmpfs $d"; done
    case $OPENCODE in /tmp/*) m="$m --ro-bind $(dirname "$OPENCODE") $(dirname "$OPENCODE")";; esac   # visible past the private /tmp
    # shellcheck disable=SC2086 # $m is a list of options built above from fixed paths
    "$BWRAP" --ro-bind / / --dev /dev --proc /proc --tmpfs /tmp --bind "$R" "$R" $m \
        --unshare-pid --unshare-ipc --die-with-parent --chdir "$WS" \
        --clearenv --setenv PATH "$PATH" --setenv HOME "$HOME" --setenv LANG "${LANG:-C.UTF-8}" \
        --setenv TMPDIR "$SRV/tmp" --setenv XDG_CONFIG_HOME "$SRV/c" --setenv XDG_DATA_HOME "$SRV/d" \
        --setenv XDG_STATE_HOME "$SRV/s" --setenv XDG_CACHE_HOME "$SRV/k" "$@"
}

#   aros_plugins SKILL_DIR NAME...
#
# Puts plugins of the deployed aros-architecture skill (Vulkan4AROS tools/archguard/opencode/)
# into the sandbox's own OpenCode config. Call it before the server starts: a plugin in the
# harness tree is installed after the project is opened, too late for the first prompt.
aros_plugins() {
    from=$1/opencode; shift
    mkdir -p "$SRV/c/opencode/plugins" || return 1
    for p in "$@"; do cp "$from/$p" "$SRV/c/opencode/plugins/" || return 1; done
}
