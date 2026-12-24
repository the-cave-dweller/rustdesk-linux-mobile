#!/bin/sh
# Run in the build copy. Preserve changelog entries supplied by the maintainer.
set -eu
version=$(cat VERSION)
previous=$(dpkg-parsechangelog -S Version)
if [ "$version" != "$previous" ]; then
    dpkg --validate-version "$version"
    dpkg --compare-versions "$version" gt "$previous"
    maintainer=$(sed -n 's/^Maintainer: //p' debian/control)
    {
        printf 'rustdesk-mobile (%s) unstable; urgency=medium\n\n' "$version"
        printf '  * Release %s.\n\n' "$version"
        printf ' -- %s  %s\n\n' "$maintainer" "$(LC_ALL=C date -Ru)"
        cat debian/changelog
    } > debian/changelog.new
    mv debian/changelog.new debian/changelog
fi
test "$(dpkg-parsechangelog -S Version)" = "$version"
