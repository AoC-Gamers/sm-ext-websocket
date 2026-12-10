#!/usr/bin/env bash
set -euo pipefail

channel="${CHANNEL:?Channel required}"
case "$channel" in
    develop) title=Develop; flags=(--prerelease --latest=false) ;;
    latest) title=Latest; flags=(--prerelease=false --latest) ;;
    *) echo "Unsupported publication channel: $channel" >&2; exit 1 ;;
esac
tag="channel/$channel"
assets=()
for sdk in sm1.12 sm1.13; do
    for platform in linux windows; do
        asset="dist/channel/sm-ext-websocket-$sdk-$channel-$platform.zip"
        test -s "$asset"
        assets+=("$asset")
    done
done

# A delayed workflow must not roll its channel back after a newer push.
remote_ref=$(git ls-remote --exit-code origin "$GITHUB_REF")
if [[ "${remote_ref%%[[:space:]]*}" != "$GITHUB_SHA" ]]; then
    echo "Skipping superseded build $GITHUB_SHA"
    exit 0
fi
tags=$(gh release list --limit 1000 --json tagName --jq '.[].tagName')
notes="$RUNNER_TEMP/websocket-channel-notes.md"
cat >"$notes" <<EOF
Actualización del canal $title.
Fecha de actualización (UTC): $(date -u +'%Y-%m-%dT%H:%M:%SZ')
Commit: $GITHUB_SERVER_URL/$GITHUB_REPOSITORY/commit/$GITHUB_SHA
CI: $GITHUB_SERVER_URL/$GITHUB_REPOSITORY/actions/runs/$GITHUB_RUN_ID/attempts/$GITHUB_RUN_ATTEMPT
EOF
if grep -Fxq "$tag" <<<"$tags"; then
    gh release delete "$tag" --yes
fi
git push origin "$GITHUB_SHA:refs/tags/$tag" --force
gh release create "$tag" --verify-tag --draft --title "$title" --notes-file "$notes"
gh release upload "$tag" "${assets[@]}"
gh release edit "$tag" --draft=false "${flags[@]}"
