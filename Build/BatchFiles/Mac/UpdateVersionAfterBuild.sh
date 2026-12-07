#!/bin/bash
# Project override of Engine/Build/BatchFiles/Mac/UpdateVersionAfterBuild.sh. UnrealBuildTool runs it
# after linking an Apple target and Xcode reads the result as CURRENT_PROJECT_VERSION (CFBundleVersion).
# The engine's script writes "<changelist>.<counter>"; the sample's build version is the Stash plugin
# version instead, so the app reports the SDK version it carries (VersionInfo in DefaultEngine.ini sets
# CFBundleShortVersionString to the same value).
#
# $1 product (project) directory, $2 platform, $3 changelist (unused)

UPLUGIN="$1/Plugins/Stash/Stash.uplugin"
VERSION=$(sed -n 's/^[[:space:]]*"VersionName"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' "$UPLUGIN" | head -1)
if [ -z "$VERSION" ]; then
	echo "UpdateVersionAfterBuild.sh: no VersionName in $UPLUGIN" >&2
	exit 1
fi

mkdir -p "$1/Intermediate/Build"
XCCONFIG_FILE="$1/Intermediate/Build/Versions.xcconfig"
{
	echo "UE_MAC_BUILD_VERSION = $VERSION"
	echo "UE_IOS_BUILD_VERSION = $VERSION"
	echo "UE_TVOS_BUILD_VERSION = $VERSION"
	echo "UE_VISIONOS_BUILD_VERSION = $VERSION"
} > "$XCCONFIG_FILE"
