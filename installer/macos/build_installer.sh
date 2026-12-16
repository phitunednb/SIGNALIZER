#!/usr/bin/env bash
#
# SIGNALIZER - macOS installer builder
#
# Creates SIGNALIZER-<version>-macOS.pkg. The user can select each component
# in the installer window:
#   - VST3 plugin  -> /Library/Audio/Plug-Ins/VST3/SIGNALIZER.vst3
#   - AU plugin    -> /Library/Audio/Plug-Ins/Components/SIGNALIZER.component
#   - Standalone   -> /Applications/SIGNALIZER.app
#   - Manuals      -> /Library/Application Support/SIGNALIZER/Manuals
#
# Build the Release artefacts first:
#   cmake -S . -B build -G Xcode
#   cmake --build build --config Release --target SIGNALIZER_All
#
# Then run:
#   ./installer/macos/build_installer.sh
#
# Optional environment variables:
#   VERSION=1.0.0                 package version
#   BUILD_DIR=/path/to/Release    where the artefacts live
#   OUT_DIR=/path/to/dist         where the .pkg is written
#   CODESIGN_IDENTITY="Developer ID Application: ..."
#                                 signs the bundles (default: ad-hoc "-")
#
# pkgbuild and productbuild come with the Xcode command line tools.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"

VERSION="${VERSION:-1.0.0}"
BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build/SIGNALIZER_artefacts/Release}"
OUT_DIR="${OUT_DIR:-${ROOT_DIR}/dist}"
CODESIGN_IDENTITY="${CODESIGN_IDENTITY:--}"

VST3_SOURCE="${BUILD_DIR}/VST3/SIGNALIZER.vst3"
AU_SOURCE="${BUILD_DIR}/AU/SIGNALIZER.component"
APP_SOURCE="${BUILD_DIR}/Standalone/SIGNALIZER.app"
MANUALS_SOURCE="${ROOT_DIR}/Manual/pdf"
MANUALS_INSTALL_DIR="Library/Application Support/SIGNALIZER/Manuals"

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "error: this script needs macOS (pkgbuild and productbuild)." >&2
    exit 1
fi

for tool in pkgbuild productbuild ditto codesign; do
    if ! command -v "${tool}" >/dev/null 2>&1; then
        echo "error: ${tool} not found. Install the Xcode command line tools." >&2
        exit 1
    fi
done

STAGE_DIR="$(mktemp -d "${TMPDIR:-/tmp}/signalizer-pkg.XXXXXX")"
trap 'rm -rf "${STAGE_DIR}"' EXIT

CHOICE_LINES=""
CHOICE_DEFS=""
PKG_REFS=""
COMPONENT_NAMES=""

stage_bundle() {
    local root="$1"
    local install_path="$2"
    local source="$3"

    mkdir -p "${root}/$(dirname "${install_path}")"
    ditto "${source}" "${root}/${install_path}"
    sign_bundle "${root}/${install_path}"
}

sign_bundle() {
    local bundle="$1"

    if [[ "${CODESIGN_IDENTITY}" == "-" ]]; then
        codesign --force --deep --sign - "${bundle}"
    else
        codesign --force --deep --sign "${CODESIGN_IDENTITY}" \
                 --options runtime --timestamp "${bundle}"
    fi
}

# id, title, description, install path of the bundle, source bundle
add_component() {
    local id="$1"
    local title="$2"
    local description="$3"
    local install_path="$4"
    local source="$5"
    local root="${STAGE_DIR}/root-${id}"
    local pkg_file="${STAGE_DIR}/signalizer-${id}.pkg"

    echo "==> ${title}"
    stage_bundle "${root}" "${install_path}" "${source}"

    pkgbuild --root "${root}" \
             --identifier "com.signalizer.signalizer.${id}" \
             --version "${VERSION}" \
             --install-location "/" \
             "${pkg_file}"

    CHOICE_LINES+="        <line choice=\"${id}\"/>
"
    CHOICE_DEFS+="    <choice id=\"${id}\" title=\"${title}\" description=\"${description}\" selected=\"true\">
        <pkg-ref id=\"com.signalizer.signalizer.${id}\"/>
    </choice>
"
    PKG_REFS+="    <pkg-ref id=\"com.signalizer.signalizer.${id}\" version=\"${VERSION}\" onConclusion=\"none\">signalizer-${id}.pkg</pkg-ref>
"
    COMPONENT_NAMES+=" ${title}"
}

if [[ -d "${VST3_SOURCE}" ]]; then
    add_component "vst3" "VST3 Plugin" \
        "VST3 plug-in for DAWs and hosts on macOS." \
        "Library/Audio/Plug-Ins/VST3/SIGNALIZER.vst3" \
        "${VST3_SOURCE}"
else
    echo "warning: VST3 not found at ${VST3_SOURCE} - skipped." >&2
fi

if [[ -d "${AU_SOURCE}" ]]; then
    add_component "au" "Audio Unit (AU)" \
        "Audio Unit plug-in for Logic, GarageBand and other AU hosts." \
        "Library/Audio/Plug-Ins/Components/SIGNALIZER.component" \
        "${AU_SOURCE}"
else
    echo "warning: AU not found at ${AU_SOURCE} - skipped." >&2
fi

if [[ -d "${APP_SOURCE}" ]]; then
    add_component "standalone" "Standalone App" \
        "Standalone application for system audio analysis." \
        "Applications/SIGNALIZER.app" \
        "${APP_SOURCE}"
else
    echo "warning: standalone app not found at ${APP_SOURCE} - skipped." >&2
fi

# The plugin and the app read the PDFs of the 29 translations from
# /Library/Application Support/SIGNALIZER/Manuals. English is embedded.
if compgen -G "${MANUALS_SOURCE}/*.pdf" > /dev/null; then
    echo "==> User Manuals"
    MANUALS_ROOT="${STAGE_DIR}/root-manuals"
    MANUALS_PKG="${STAGE_DIR}/signalizer-manuals.pkg"

    mkdir -p "${MANUALS_ROOT}/${MANUALS_INSTALL_DIR}"
    cp "${MANUALS_SOURCE}"/*.pdf "${MANUALS_ROOT}/${MANUALS_INSTALL_DIR}/"

    pkgbuild --root "${MANUALS_ROOT}" \
             --identifier "com.signalizer.signalizer.manuals" \
             --version "${VERSION}" \
             --install-location "/" \
             "${MANUALS_PKG}"

    CHOICE_LINES+="        <line choice=\"manuals\"/>\n"
    CHOICE_DEFS+="    <choice id=\"manuals\" title=\"User Manuals\" description=\"User manual PDFs in 30 languages.\" selected=\"true\">
        <pkg-ref id=\"com.signalizer.signalizer.manuals\"/>
    </choice>
"
    PKG_REFS+="    <pkg-ref id=\"com.signalizer.signalizer.manuals\" version=\"${VERSION}\" onConclusion=\"none\">signalizer-manuals.pkg</pkg-ref>
"
    COMPONENT_NAMES+=" User Manuals"
else
    echo "warning: no manual PDFs found at ${MANUALS_SOURCE} - skipped." >&2
fi

if [[ -z "${PKG_REFS}" ]]; then
    echo "error: no artefacts found in ${BUILD_DIR}. Build the Release target first." >&2
    exit 1
fi

DISTRIBUTION="${STAGE_DIR}/Distribution.xml"

cat > "${DISTRIBUTION}" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>SIGNALIZER ${VERSION}</title>
    <organization>com.signalizer</organization>
    <options customize="always" require-script="false" rootVolumeOnly="true"/>
    <domains enable_localSystem="true" enable_currentUserHome="false" enable_anywhere="false"/>
    <volume-check>
        <allowed-os-versions>
            <os-version min="10.13"/>
        </allowed-os-versions>
    </volume-check>
    <choices-outline>
${CHOICE_LINES}    </choices-outline>
${CHOICE_DEFS}${PKG_REFS}</installer-gui-script>
EOF

mkdir -p "${OUT_DIR}"

UNSIGNED_PKG="${STAGE_DIR}/SIGNALIZER-${VERSION}-macOS-unsigned.pkg"
FINAL_PKG="${OUT_DIR}/SIGNALIZER-${VERSION}-macOS.pkg"

echo "==> productbuild"
productbuild --distribution "${DISTRIBUTION}" \
             --package-path "${STAGE_DIR}" \
             "${UNSIGNED_PKG}"

if [[ "${CODESIGN_IDENTITY}" == "-" ]]; then
    mv "${UNSIGNED_PKG}" "${FINAL_PKG}"
else
    echo "==> productsign"
    productsign --sign "${CODESIGN_IDENTITY}" "${UNSIGNED_PKG}" "${FINAL_PKG}"
fi

echo
echo "Done: ${FINAL_PKG}"
echo "Components:${COMPONENT_NAMES}"
