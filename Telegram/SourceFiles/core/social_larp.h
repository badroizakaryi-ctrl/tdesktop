/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtCore/QString>
#include <QtCore/QVector>
#include <cstdint>

namespace Window {
class SessionController;
} // namespace Window

namespace Core {

struct SocialGift {
	QString title;
	int64 stars = 0;
	QString model;
	QString backdrop;
	bool unique = false;
};

struct SocialLarpState {
	bool enabled = false;
	QString targetUsername;
	QString customUsername;
	QString customPhone;
	QString customAvatarPath;
	int64 customStars = -1;
	QString walletBalance;
	QVector<SocialGift> addedGifts;
};

class SocialLarp final {
public:
	static SocialLarp &Instance();

	void load();
	void save() const;

	[[nodiscard]] const SocialLarpState &state() const { return _state; }
	void setState(SocialLarpState next);
	void reset();

	[[nodiscard]] bool enabled() const { return _state.enabled; }
	[[nodiscard]] QString overrideUsername(const QString &original) const;
	[[nodiscard]] QString overridePhone(const QString &original) const;
	[[nodiscard]] int64 overrideStars(int64 original) const;
	[[nodiscard]] QString walletSpoofScript() const;

private:
	SocialLarp();
	[[nodiscard]] QString configPath() const;

	SocialLarpState _state;
	bool _loaded = false;
};

void ShowSocialLarpBox(not_null<Window::SessionController*> controller);

} // namespace Core
