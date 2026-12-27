#pragma once
// Notifications-only configuration profile that suppresses macOS
// background-item (BTM) advisory notifications, shared by the Linux
// and Windows `lsm guest-agent btm-profile` commands so both write
// byte-identical files.
//
// com.apple.notificationsettings allows manual install, unlike
// com.apple.servicemanagement which macOS Tahoe rejects without a
// user-approved MDM server (measured 2026-12-08). LSM never stages
// this file into the guest; the user installs it explicitly in macOS
// (admin password) or not at all. Side effect: BTM advisories for
// every app are suppressed, not only LSM's.
#include <string>

namespace lsm::runtime {

inline const std::string& btm_notifications_profile() {
    static const std::string profile = R"PROFILE(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>PayloadContent</key>
	<array>
		<dict>
			<key>NotificationSettings</key>
			<array>
				<dict>
					<key>AlertType</key><integer>0</integer>
					<key>BadgesEnabled</key><false/>
					<key>BundleIdentifier</key>
					<string>com.apple.btmnotificationagent</string>
					<key>CriticalAlertEnabled</key><false/>
					<key>NotificationsEnabled</key><false/>
					<key>ShowInLockScreen</key><false/>
					<key>ShowInNotificationCenter</key><false/>
					<key>SoundsEnabled</key><false/>
				</dict>
			</array>
			<key>PayloadDisplayName</key><string>Notifications</string>
			<key>PayloadIdentifier</key>
			<string>com.lsm.btm-notifications.notifications</string>
			<key>PayloadType</key>
			<string>com.apple.notificationsettings</string>
			<key>PayloadUUID</key>
			<string>4D6AD8A3-D87F-4A0A-97C1-792760217A7F</string>
			<key>PayloadVersion</key><integer>1</integer>
		</dict>
	</array>
	<key>PayloadDescription</key>
	<string>Suppresses background-item advisory notifications. This affects advisories for every app, not only LSM.</string>
	<key>PayloadDisplayName</key>
	<string>Linux Subsystem for macOS Background Item Notifications</string>
	<key>PayloadIdentifier</key>
	<string>com.lsm.btm-notifications</string>
	<key>PayloadOrganization</key>
	<string>Linux Subsystem for macOS</string>
	<key>PayloadRemovalDisallowed</key><false/>
	<key>PayloadScope</key><string>System</string>
	<key>PayloadType</key><string>Configuration</string>
	<key>PayloadUUID</key>
	<string>2CB05D74-E4FD-440E-8A61-AF1C49E30E2B</string>
	<key>PayloadVersion</key><integer>1</integer>
</dict>
</plist>
)PROFILE";
    return profile;
}

// Parity item 149: the btm-profile
// command's path in its answers.
// Linux streams the std::filesystem
// path itself, which prints quoted
// (std::quoted on the string: double
// quotes around it, '"' and '\'
// escaped), so it answers
//   Wrote "com.lsm.btm-notifications.mobileconfig"
// and the same quoting in both error
// lines. The Windows command printed
// out.string() bare, so a script
// reading the written path (or the
// refusal) saw a different line for
// the same command. Both commands
// now format through here; the brand
// word stays each OS's own (LSM /
// WSM).
inline std::string btm_profile_path_display(
        const std::string& path) {
    std::string out = "\"";
    for (char c : path) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    out += '"';
    return out;
}

inline std::string btm_profile_exists_error(
        const std::string& path) {
    return "Error: " +
        btm_profile_path_display(path) +
        " already exists; not overwriting.\n";
}

inline std::string btm_profile_cannot_write_error(
        const std::string& path) {
    return "Error: cannot write " +
        btm_profile_path_display(path) + "\n";
}

inline std::string btm_profile_wrote_message(
        const std::string& path,
        const std::string& brand) {
    return "Wrote " +
        btm_profile_path_display(path) + "\n"
        "Copy it into macOS and double-click it to install "
        "(macOS asks for the admin password). " + brand +
        " does not stage or install it automatically.\n";
}

} // namespace lsm::runtime
