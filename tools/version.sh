#!/bin/sh
# SPDX-License-Identifier: MIT
#
# ebasic's version from git: the last "v*" tag, then the number of commits
# since it and the current commit when not on the tag, e.g. "0.1-12-a07a4c5".
# Local changes to tracked files count as one more commit, so that the
# number does not change when they are committed.
#
# usage: tools/version.sh            prints the version
#        tools/version.sh -o file    writes '#define BAS_VERSION "..."' to
#                                    <file>, only if it changed (no rebuild)
# Without git (e.g. an archive), the version is "unknown".

top=$(dirname "$0")/..
v=$(cd "$top" && {
	tag=$(git describe --tags --match 'v*' --abbrev=0 2>/dev/null) || exit 1
	n=$(git rev-list --count "$tag"..HEAD)
	git diff --quiet HEAD -- 2>/dev/null || n=$((n + 1))
	if [ "$n" -gt 0 ]; then
		echo "${tag#v}-$n-$(git log -1 --pretty=%h --abbrev=7)"
	else
		echo "${tag#v}"
	fi
}) || v=unknown

if [ "$1" != "-o" ]; then
	echo "$v"
	exit 0
fi
line="#define BAS_VERSION \"$v\""
[ "$(cat "$2" 2>/dev/null)" = "$line" ] || echo "$line" > "$2"
