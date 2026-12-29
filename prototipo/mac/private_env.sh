# Sourced by the two Mac launchers under /bin/bash. Keep configuration in
# shell variables until needed. Only build inputs cross into the toolchain.
# A denylist would leak tokens exported for other programs on this Mac.
set +a
for name in $(compgen -e); do
    case "$name" in
        HOME|USER|LOGNAME|TMPDIR|PATH|LANG|LC_ALL|LC_CTYPE|__CF_USER_TEXT_ENCODING|DEVELOPER_DIR|SDKROOT|TOOLCHAINS|HF_HOME|CODOL_WHISPER_TINY) ;;
        *) export -n "$name" ;;
    esac
done
unset name OPENAI_API_KEY GOOGLE_API_KEY GEMINI_API_KEY CODOL_EMPREMTA_TOKEN EMPREMTA_TOKEN
