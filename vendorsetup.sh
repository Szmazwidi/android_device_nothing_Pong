# Shebang is intentionally missing - do not run as a script

(
    set -e -o pipefail
    blob=vendor/nothing/Pong/proprietary/vendor/lib64/libhyperzoom.arcsoft.so
    [ -f "$blob.part00" ] && [ -f "$blob.part01" ] || exit 0
    if [ -f "$blob" ] && cat "$blob.part00" "$blob.part01" | cmp -s - "$blob"; then
        exit 0
    fi
    tmp=$(mktemp "$blob.XXXXXX")
    trap 'rm -f -- "$tmp"' EXIT
    cat "$blob.part00" "$blob.part01" > "$tmp"
    if [ -f "$blob" ]; then
        chmod --reference="$blob" "$tmp"
    else
        chmod =rw "$tmp"
    fi
    mv -f -- "$tmp" "$blob"
)
