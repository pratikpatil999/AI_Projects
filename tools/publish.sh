#!/bin/sh
# Publish this repo's HEAD to a larger GitHub repo under $PREFIX, without a full local clone.
# Only this folder lives on the laptop; the rest of the GitHub repo (e.g. AI_Projects/Gemini_CLI)
# is never checked out. The GitHub commit merges this repo's history in, as `git subtree` does.
#
#   sh tools/publish.sh          # dry run: shows what would be published and runs the safety scan
#   sh tools/publish.sh --push   # creates the publish commit and pushes it
#
# One-time setup:  git remote add github <url>
#                  git config remote.github.promisor true
#                  git config remote.github.partialclonefilter blob:none
set -e
PREFIX=${PUBLISH_PREFIX:-AI_Projects/Claude_CLI}
REMOTE=${PUBLISH_REMOTE:-github}
BRANCH=${PUBLISH_BRANCH:-main}
PUSH=0; [ "$1" = "--push" ] && PUSH=1

cd "$(git rev-parse --show-toplevel)"
die() { echo "publish: $*" >&2; exit 1; }
[ -z "$(git status --porcelain)" ] || die "working tree not clean - commit first"
git remote get-url "$REMOTE" >/dev/null 2>&1 || die "no remote '$REMOTE' (see setup in this script)"

head=$(git rev-parse HEAD)
idx=$(git rev-parse --git-path publish-index)
trap 'rm -f "$idx" "$idx.pat"' EXIT
gi() { GIT_INDEX_FILE="$idx" git "$@"; }

# --- Base: current GitHub branch (or nothing, for the first publish) ---
base=""
if git ls-remote --exit-code --heads "$REMOTE" "$BRANCH" >/dev/null 2>&1; then
    git fetch -q "$REMOTE" "+refs/heads/$BRANCH:refs/remotes/$REMOTE/$BRANCH"
    base=$(git rev-parse "refs/remotes/$REMOTE/$BRANCH")
fi

last=""
if [ -n "$base" ] && remote_sub=$(git rev-parse -q --verify "$base:$PREFIX" 2>/dev/null); then
    # The GitHub copy must match a commit of ours, otherwise someone edited it on GitHub.
    last=$(git log --format='%H %T' "$head" | awk -v t="$remote_sub" '$2==t{print $1; exit}')
    [ -n "$last" ] || die "$PREFIX on GitHub was changed outside this repo - merge those changes here first"
fi

# --- Build the new tree: base tree with $PREFIX replaced by our HEAD ---
if [ -n "$base" ]; then
    gi read-tree "$base"
    gi rm -r -q --cached --ignore-unmatch -- "$PREFIX" >/dev/null
else
    gi read-tree --empty
    add_file() { gi update-index --add --cacheinfo "100644,$(git hash-object -w --stdin),$1"; }
    add_file README.md <<EOF
# AI Projects

Projects built with AI coding assistants.

| Folder | Tool | Contents |
|--------|------|----------|
| [AI_Projects/Claude_CLI](AI_Projects/Claude_CLI/) | Claude Code | ESP-IDF firmware projects (ESP32-C3, Matter, Wi-Fi CSI sensing) |
| [AI_Projects/Gemini_CLI](AI_Projects/Gemini_CLI/) | Gemini CLI | Planned |
EOF
    add_file .gitignore < .gitignore
    add_file AI_Projects/Gemini_CLI/README.md <<EOF
# Gemini CLI projects

Planned.
EOF
fi
gi read-tree --prefix="$PREFIX/" "$head"
tree=$(gi write-tree)

if [ -n "$base" ] && [ "$tree" = "$(git rev-parse "$base^{tree}")" ]; then
    echo "publish: GitHub is already up to date with $(git log -1 --format='%h %s' "$head")"; exit 0
fi

# --- Safety scan of what will be public ---
fail=0
blocked_re='(^|/)(CLAUDE\.md|GEMINI\.md|sdkconfig|sdkconfig\.old|sdkconfig\.secrets|secrets\.h|\.env(\..+)?)$'
blocked_re="$blocked_re"'|(^|/)(\.claude|\.gemini|build|managed_components|logs|certs|factory|factory_data|mfg_binaries)/'
blocked_re="$blocked_re"'|\.(der|pem|key|p12|pfx|log)$|onb_codes\.csv$|-qrcode\.png$'
bad=$(git ls-tree -r --name-only "$tree" -- "$PREFIX" | grep -v '\.example$' | grep -E "$blocked_re" || true)
[ -z "$bad" ] || { echo "publish: BLOCKED files:" >&2; echo "$bad" >&2; fail=1; }

if git grep -q -E '^[[:space:]]*CONFIG_[A-Z0-9_]*(SSID|PASSWORD|PASSPHRASE|PASSWD|TOKEN|SECRET|API_KEY)[A-Z0-9_]*="[^"]+"' \
        "$tree" -- "$PREFIX" ":(exclude)*.example"; then
    echo "publish: BLOCKED - a file sets a credential CONFIG_ value" >&2; fail=1
fi

pat_file=$(git rev-parse --git-path info/secret-patterns)
if [ -f "$pat_file" ]; then
    sed -e 's/\r$//' -e '/^[[:space:]]*#/d' -e '/^[[:space:]]*$/d' "$pat_file" > "$idx.pat"
    if [ -s "$idx.pat" ]; then
        hits=$(git grep -l -i -F -f "$idx.pat" "$tree" -- "$PREFIX" | sed "s/^$tree://" || true)
        hits_msg=$(git log --format=%B "${last:+$last..}$head" | grep -c -i -F -f "$idx.pat" || true)
        [ -z "$hits" ] || { echo "publish: BLOCKED - secret string in:" >&2; echo "$hits" >&2; fail=1; }
        [ "$hits_msg" = "0" ] || { echo "publish: BLOCKED - secret string in a commit message" >&2; fail=1; }
    else
        echo "publish: warning - $pat_file has no patterns" >&2
    fi
fi
[ $fail -eq 0 ] || die "aborted, nothing pushed"

# --- Report ---
echo "Publishing to $(git remote get-url "$REMOTE") ($BRANCH) under $PREFIX/"
echo "Commits:"; git log --oneline "${last:+$last..}$head" | sed 's/^/  /'
echo "Files:"
if [ -n "$base" ]; then git diff --stat "$base" "$tree" | sed 's/^/  /'
else git ls-tree -r --name-only "$tree" | sed 's/^/  /'; fi

[ $PUSH -eq 1 ] || { echo "(dry run - re-run with --push to publish)"; exit 0; }

subject=$(git log -1 --format=%s "$head")
msg=$(printf 'Update %s: %s\n\ngit-subtree-dir: %s\ngit-subtree-split: %s\n' "$PREFIX" "$subject" "$PREFIX" "$head")
if [ -n "$base" ]; then
    commit=$(printf '%s\n' "$msg" | git commit-tree "$tree" -p "$base" -p "$head")
else
    commit=$(printf '%s\n' "$msg" | git commit-tree "$tree" -p "$head")
fi
git push "$REMOTE" "$commit:refs/heads/$BRANCH"
git update-ref "refs/remotes/$REMOTE/$BRANCH" "$commit"
echo "publish: pushed $(git rev-parse --short "$commit")"
