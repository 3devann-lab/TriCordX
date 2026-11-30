#ifndef CONFIG_H
#define CONFIG_H

#define DISCORD_GATEWAY_QUERY "/?v=10&encoding=json&compress=zlib-stream"
#define DISCORD_GATEWAY_URL "wss://gateway.discord.gg" DISCORD_GATEWAY_QUERY
#define DISCORD_REMOTE_AUTH_URL "wss://remote-auth-gateway.discord.gg/?v=2"
#define DISCORD_QR_BASE_URL "https://discord.com/ra/"

#define APP_NAME "TriCord"

#define STRINGIFY(x) #x
#define TOSTRING(x) STRINGIFY(x)

#define APP_VERSION                                                                                                    \
	TOSTRING(APP_VERSION_MAJOR)                                                                                        \
	"." TOSTRING(APP_VERSION_MINOR) "." TOSTRING(APP_VERSION_MICRO)
#define APP_USER_AGENT "TriCord/" APP_VERSION " (Nintendo 3DS)"

#define HTTP_TIMEOUT_SECONDS 30

#define TOP_SCREEN_WIDTH 400
#define TOP_SCREEN_HEIGHT 240
#define BOTTOM_SCREEN_WIDTH 320
#define BOTTOM_SCREEN_HEIGHT 240

#define CONFIG_DIR_PATH "sdmc:/3ds/TriCord"

#include "core/i18n.h"
#include <3ds.h>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct Theme {
	u32 bg;
	u32 bg_dark;
	u32 bg_light;
	u32 accent;
	u32 selection;
	u32 separator;
	u32 header_border;
	u32 overlay;
	u32 pure_white;

	u32 text;
	u32 text_muted;
	u32 link;

	u32 embed_bg;
	u32 embed_media_bg;
	u32 reaction_bg;
	u32 reaction_me_bg;
	u32 input_bg;

	u32 success;
	u32 error;

	// Light themes swap a few hard-coded highlight colours for paler ones.
	bool light = false;

	std::string name;
	std::string author;
	std::string description;
};

class Config {
  public:
	struct Account {
		std::string name;
		std::string token;
	};

	static Config &getInstance() {
		static Config instance;
		return instance;
	}

	void load();
	void save();

	void loadSettings();
	void saveSettings();

	std::string getToken() const;
	void setToken(const std::string &newToken);

	const std::vector<Account> &getAccounts() const { return accounts; }
	void addAccount(const std::string &name, const std::string &token);
	void removeAccount(int index);
	void selectAccount(int index);
	int getCurrentAccountIndex() const { return currentAccountIndex; }
	void updateCurrentAccountName(const std::string &name);

	bool hasToken() const { return !accounts.empty(); }

	int getTimezoneOffset() const { return timezoneOffset; }
	void setTimezoneOffset(int offset);

	std::string getLanguage() const { return language; }
	void setLanguage(const std::string &lang) {
		language = lang;
		Core::I18n::getInstance().loadLanguage(lang);
		saveSettings();
	}

	const Theme &getTheme() const;
	void setCustomTheme(const Theme &theme) { customTheme = theme; }

	bool isCustomThemeEnabled() const { return customThemeEnabled; }
	void setCustomThemeEnabled(bool enabled);

	std::string getSelectedThemeName() const { return selectedThemeName; }
	void setSelectedThemeName(const std::string &name);

	// 0 Dark, 1 Light, then the built-in presets in ThemePresets.
	int getThemeType() const { return themeType; }
	void setThemeType(int type);
	static int getThemeTypeCount();
	static std::string getThemeTypeName(int type);
	bool isLightTheme() const { return getTheme().light; }
	bool isTypingIndicatorEnabled() const { return typingIndicatorEnabled; }
	void setTypingIndicatorEnabled(bool enabled);
	bool isNotificationSoundEnabled() const { return notificationSound; }
	void setNotificationSoundEnabled(bool enabled);
	bool isFileLoggingEnabled() const { return fileLoggingEnabled; }
	void setFileLoggingEnabled(bool enabled);

	bool isShowAvatarsEnabled() const { return showAvatars; }
	void setShowAvatarsEnabled(bool enabled);
	bool isShowServerIconsEnabled() const { return showServerIcons; }
	void setShowServerIconsEnabled(bool enabled);
	bool isShowHiddenChannelsEnabled() const { return showHiddenChannels; }
	void setShowHiddenChannelsEnabled(bool enabled);

	bool isDisclaimerAccepted() const { return disclaimerAccepted; }
	void setDisclaimerAccepted(bool accepted);

	int getMicVolume() const { return micVolume; }
	void setMicVolume(int volumePercent);

	// New 3DS hardware H.264 decoding for the video player. Off unless chosen, since it is experimental.
	bool isHardwareVideoEnabled() const { return hardwareVideo; }
	void setHardwareVideoEnabled(bool enabled);
	int getVideoVolume() const { return videoVolume; }
	void setVideoVolume(int volumePercent);

	// L+R (debug log) and R+L (stats) overlays.
	bool isDebugShortcutsEnabled() const { return debugShortcuts; }
	void setDebugShortcutsEnabled(bool enabled);
	// Resolve Discord's hosts through Google DNS instead of the network's own resolver.
	bool isGoogleDnsEnabled() const { return googleDns; }
	void setGoogleDnsEnabled(bool enabled);

	// Battery and Wi-Fi icons in the bottom screen header.
	bool isStatusBarEnabled() const { return statusBar; }
	void setStatusBarEnabled(bool enabled);
	// Blink the notification light for DMs and mentions.
	bool isNotifyLedEnabled() const { return notifyLed; }
	void setNotifyLedEnabled(bool enabled);
	// Post DMs and mentions to the HOME Menu Notifications applet.
	bool isHomeNotificationsEnabled() const { return homeNotifications; }
	void setHomeNotificationsEnabled(bool enabled);
	// Closing the lid sets your status to Idle until it opens again.
	bool isIdleOnLidCloseEnabled() const { return idleOnLidClose; }
	void setIdleOnLidCloseEnabled(bool enabled);
	// Keep downloaded avatars, icons and emoji on the SD card.
	bool isImageCacheEnabled() const { return imageCache; }
	void setImageCacheEnabled(bool enabled);
	// Keep recent messages on the SD card so channels open instantly.
	bool isMessageCacheEnabled() const { return messageCache; }
	void setMessageCacheEnabled(bool enabled);
	// Look for a newer TriCord.cia on startup.
	bool isUpdateCheckEnabled() const { return updateCheck; }
	void setUpdateCheckEnabled(bool enabled);
	// The 3DS system keyboard instead of TriCord's own.
	bool isSystemKeyboardEnabled() const { return systemKeyboard; }
	bool isAutocorrectEnabled() const { return autocorrect; }
	void setAutocorrectEnabled(bool enabled);
	bool isGrammarFixEnabled() const { return grammarFix; }
	void setGrammarFixEnabled(bool enabled);

	void setSystemKeyboardEnabled(bool enabled);
	int getUserVolume(const std::string &userId) const;
	void setUserVolume(const std::string &userId, int volumePercent);

	void loadTheme();

	std::vector<std::string> getAvailableThemes();
	bool loadThemeFromFile(const std::string &name);
	void deleteTheme(const std::string &name);

  private:
	Config();
	std::vector<Account> accounts;
	int currentAccountIndex;
	int timezoneOffset;
	std::string language;
	int themeType;
	bool typingIndicatorEnabled;
	bool notificationSound;
	bool fileLoggingEnabled;
	bool disclaimerAccepted;
	bool showAvatars;
	bool showServerIcons;
	bool showHiddenChannels;

	int micVolume;
	bool hardwareVideo = false;
	int videoVolume = 100;
	bool debugShortcuts = true;
	bool googleDns = false;
	bool systemKeyboard = false;
	bool autocorrect = true;
	bool grammarFix = true;
	bool statusBar = true;
	bool notifyLed = true;
	bool homeNotifications = true;
	bool idleOnLidClose = true;
	bool imageCache = true;
	bool messageCache = true;
	bool updateCheck = true;
	std::unordered_map<std::string, int> userVolumes;

	bool customThemeEnabled;
	std::string selectedThemeName;
	Theme customTheme;

	mutable std::recursive_mutex mutex;

	static Theme getDarkPreset();
	static Theme getLightPreset();
	static Theme getPreset(int type);
	Theme presetTheme;
};

#endif // CONFIG_H
