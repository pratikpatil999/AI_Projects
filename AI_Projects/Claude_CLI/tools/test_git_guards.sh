#!/bin/sh
# Verifies .gitignore + .githooks block private files and secret strings.
# Runs in a throw-away repo; never touches the real one.  Usage: sh tools/test_git_guards.sh
REPO=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1
git init -q -b main .
git config user.name test; git config user.email test@example.invalid
cp "$REPO/.gitignore" "$REPO/.gitattributes" .
cp -r "$REPO/.githooks" .
git config core.hooksPath .githooks
printf '# test patterns\nFakeHomeSSID-42\nfake-pass-XYZ\n' > .git/info/secret-patterns

pass=0; fail=0
ok()  { echo "PASS: $1"; pass=$((pass+1)); }
bad() { echo "FAIL: $1"; fail=$((fail+1)); }
reset_index() { git reset -q 2>/dev/null; git rm -r -q --cached . >/dev/null 2>&1; }

git add .gitignore .gitattributes .githooks && git commit -q -m "base" || bad "base commit"

# 1. Ignored paths are not picked up by `git add -A`.
mkdir -p proj/build proj/managed_components proj/.claude logs proj/certs
for f in CLAUDE.md proj/CLAUDE.md proj/GEMINI.md proj/.gemini/settings.json proj/sdkconfig proj/sdkconfig.old proj/sdkconfig.secrets \
         proj/main/secrets.h .env proj/build/app.bin proj/managed_components/x.c \
         proj/.claude/settings.json logs/run.log proj/certs/dac.der proj/pai.pem; do
    mkdir -p "$(dirname "$f")"; echo x > "$f"
done
git add -A
leaked=$(git diff --cached --name-only)
[ -z "$leaked" ] && ok "ignored files not staged by git add -A" || bad "staged by add -A: $leaked"

# 2. Force-added private files are rejected by pre-commit.
for f in CLAUDE.md proj/CLAUDE.md proj/GEMINI.md proj/.gemini/settings.json proj/sdkconfig proj/sdkconfig.old proj/sdkconfig.secrets \
         proj/main/secrets.h .env proj/build/app.bin proj/managed_components/x.c \
         proj/.claude/settings.json logs/run.log proj/certs/dac.der proj/pai.pem; do
    git add -f "$f"
    if git commit -q -m "try $f" 2>/dev/null; then bad "committed $f"; git reset -q --soft HEAD~1; else ok "blocked $f"; fi
    git reset -q
done

# 3. Secret string in a source file (case-insensitive).
mkdir -p proj/main; echo 'const char *s = "fakehomessid-42";' > proj/main/app.c
git add proj/main/app.c
git commit -q -m "src" 2>/dev/null && { bad "secret in source committed"; git reset -q --soft HEAD~1; } || ok "blocked secret in source"
git reset -q

# 4. Secret string in README.
echo "Connect to FakeHomeSSID-42" > proj/README.md; git add proj/README.md
git commit -q -m "readme" 2>/dev/null && { bad "secret in README committed"; git reset -q --soft HEAD~1; } || ok "blocked secret in README"
git reset -q; rm proj/README.md

# 5. Credential CONFIG_ value in sdkconfig.defaults.
echo 'CONFIG_WIFI_PASSWORD="hunter2"' > proj/sdkconfig.defaults; git add proj/sdkconfig.defaults
git commit -q -m "defaults" 2>/dev/null && { bad "credential in sdkconfig.defaults committed"; git reset -q --soft HEAD~1; } || ok "blocked credential in sdkconfig.defaults"
git reset -q; rm proj/sdkconfig.defaults

# 6. Secret in commit message.
echo 'int x;' > proj/main/app.c; git add proj/main/app.c
git commit -q -m "wifi is fake-pass-XYZ" 2>/dev/null && { bad "secret in commit message committed"; git reset -q --soft HEAD~1; } || ok "blocked secret in commit message"

# 7. Clean files (incl. placeholder example) are allowed.
printf 'CONFIG_WIFI_SSID="YOUR_SSID"\nCONFIG_WIFI_PASSWORD="YOUR_PASSWORD"\n' > proj/sdkconfig.secrets.example
git add proj/main/app.c proj/sdkconfig.secrets.example
git commit -q -m "clean commit" 2>/dev/null && ok "clean commit allowed" || bad "clean commit rejected"

echo "---- $pass passed, $fail failed"
[ $fail -eq 0 ]
