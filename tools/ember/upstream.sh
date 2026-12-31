#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# What is new upstream, and would our patches still apply? Changes no branch and no file.
#
#   tools/ember/upstream.sh news <remote/branch> [since]   new commits there that touch files we patch
#   tools/ember/upstream.sh dry-run <commit>               our patches, one by one, on that base
#
# For example, after `git remote add fritchii https://github.com/Frizti/Fritchii` and a fetch:
#   tools/ember/upstream.sh news fritchii/v65
# `since` is a date; without it, everything the remote has and we don't is listed.
# EMBER_BASE names the upstream commit our patches start from.
set -euo pipefail

base=${EMBER_BASE:-61fa4fdda878f80337f538ead46ec6289e751a9c}

usage() { sed -n '6,14s/^# \{0,1\}//p' "$0" >&2; exit 2; }

news() {
    local target=$1 since=${2:-}
    local -a files args
    # Only files that exist in the base: nobody upstream edits the ones we added.
    mapfile -t files < <(git diff --name-only --diff-filter=MD "$base" HEAD)
    if (( ${#files[@]} == 0 )); then echo "We patch no upstream file."; return; fi
    args=(--no-merges --cherry-pick --right-only --date=short "--format=%h %ad %an: %s" "HEAD...$target")
    if [ -n "$since" ]; then args+=("--since=$since"); fi
    echo "New on $target in the ${#files[@]} upstream files we change:"
    git log "${args[@]}" -- "${files[@]}"
}

dry_run() {
    local onto tree commit parent merged clean=0 conflicts=0 empty=0
    onto=$(git rev-parse --verify "$1^{commit}")
    tree=$onto
    while read -r commit; do
        parent=$(git rev-parse "$commit^")
        # A cherry-pick without a working tree: merge the commit into the new base, from its parent.
        if merged=$(git merge-tree --write-tree --name-only --no-messages --merge-base="$parent" "$tree" "$commit"); then
            if [ "$merged" = "$(git rev-parse "$tree^{tree}")" ]; then
                printf 'already there  '; empty=$((empty + 1))
            else
                printf 'applies        '; clean=$((clean + 1))
                # merge-tree wants commits: this one is only an object, on no branch.
                tree=$(GIT_AUTHOR_NAME=dry-run GIT_AUTHOR_EMAIL=dry-run@localhost GIT_COMMITTER_NAME=dry-run \
                    GIT_COMMITTER_EMAIL=dry-run@localhost git commit-tree "$merged" -p "$tree" -m dry-run)
            fi
            git log -1 --format='%h %s' "$commit"
        else
            printf 'CONFLICT       '; conflicts=$((conflicts + 1))
            git log -1 --format='%h %s' "$commit"
            tail -n +2 <<< "$merged" | sed 's/^/                 /'
        fi
    done < <(git rev-list --reverse --no-merges "$base..HEAD")
    echo "$clean apply, $empty already there, $conflicts conflict (left out, so later ones may differ)"
    (( conflicts == 0 ))
}

case ${1:-} in
    news) (( $# == 2 || $# == 3 )) || usage; news "${@:2}" ;;
    dry-run) (( $# == 2 )) || usage; dry_run "$2" ;;
    *) usage ;;
esac
