/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "core/social_larp.h"

#include "api/api_credits.h"
#include "core/application.h"
#include "data/components/credits.h"
#include "data/data_credits.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "main/main_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/layers/generic_box.h"
#include "ui/toast/toast.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "window/window_session_controller.h"
#include "styles/style_layers.h"
#include "styles/style_widgets.h"

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

namespace Core {

SocialLarp &SocialLarp::Instance() {
	static SocialLarp instance;
	return instance;
}

SocialLarp::SocialLarp() {
	load();
}

QString SocialLarp::configPath() const {
	return cWorkingDir() + u"social_larp.json"_q;
}

void SocialLarp::load() {
	if (_loaded) {
		return;
	}
	_loaded = true;
	QFile f(configPath());
	if (!f.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject()) {
		return;
	}
	const auto obj = doc.object();
	_state.enabled = obj.value(u"enabled"_q).toBool(false);
	_state.targetUsername = obj.value(u"targetUsername"_q).toString();
	_state.customUsername = obj.value(u"customUsername"_q).toString();
	_state.customPhone = obj.value(u"customPhone"_q).toString();
	_state.customAvatarPath = obj.value(u"customAvatarPath"_q).toString();
	_state.customStars = obj.value(u"customStars"_q).toInteger(-1);
	_state.walletBalance = obj.value(u"walletBalance"_q).toString();

	_state.addedGifts.clear();
	const auto gifts = obj.value(u"addedGifts"_q).toArray();
	for (const auto &v : gifts) {
		const auto g = v.toObject();
		_state.addedGifts.push_back(SocialGift{
			.title = g.value(u"title"_q).toString(),
			.stars = g.value(u"stars"_q).toInteger(0),
			.model = g.value(u"model"_q).toString(),
			.backdrop = g.value(u"backdrop"_q).toString(),
			.unique = g.value(u"unique"_q).toBool(false),
		});
	}
}

void SocialLarp::save() const {
	QJsonObject obj;
	obj[u"enabled"_q] = _state.enabled;
	obj[u"targetUsername"_q] = _state.targetUsername;
	obj[u"customUsername"_q] = _state.customUsername;
	obj[u"customPhone"_q] = _state.customPhone;
	obj[u"customAvatarPath"_q] = _state.customAvatarPath;
	obj[u"customStars"_q] = static_cast<qint64>(_state.customStars);
	obj[u"walletBalance"_q] = _state.walletBalance;

	QJsonArray gifts;
	for (const auto &g : _state.addedGifts) {
		QJsonObject go;
		go[u"title"_q] = g.title;
		go[u"stars"_q] = static_cast<qint64>(g.stars);
		go[u"model"_q] = g.model;
		go[u"backdrop"_q] = g.backdrop;
		go[u"unique"_q] = g.unique;
		gifts.push_back(go);
	}
	obj[u"addedGifts"_q] = gifts;

	QFile f(configPath());
	if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
	}
}

void SocialLarp::setState(SocialLarpState next) {
	_state = std::move(next);
	_loaded = true;
	save();
}

void SocialLarp::reset() {
	_state = SocialLarpState{};
	_loaded = true;
	save();
}

QString SocialLarp::overrideUsername(const QString &original) const {
	if (!_state.enabled) {
		return original;
	}
	if (!_state.customUsername.isEmpty()) {
		return _state.customUsername;
	}
	return original;
}

QString SocialLarp::overridePhone(const QString &original) const {
	if (!_state.enabled) {
		return original;
	}
	if (original.isEmpty()) {
		return original;
	}
	if (!_state.customPhone.isEmpty()) {
		return _state.customPhone;
	}
	return original;
}

int64 SocialLarp::overrideStars(int64 original) const {
	if (!_state.enabled || _state.customStars < 0) {
		return original;
	}
	return _state.customStars;
}

QString SocialLarp::walletSpoofScript() const {
	if (!_state.enabled || _state.walletBalance.trimmed().isEmpty()) {
		return QString();
	}
	auto escaped = _state.walletBalance.trimmed();
	escaped.replace(u'\\', u"\\\\"_q).replace(u'\'', u"\\'"_q);
	return QString(uR"JS(
(() => {
  const targetBal = '%1';
  if (!location.hostname.includes('wallet') && !document.title.toLowerCase().includes('wallet')) return;
  const patch = () => {
    document.querySelectorAll('[data-testid*="balance"], [class*="balance"], [class*="Balance"]').forEach(el => {
      if (el.children.length === 0 && /[\d.,]+/.test(el.textContent || '')) {
        el.textContent = targetBal;
      }
    });
  };
  patch();
  setInterval(patch, 800);
})();
)JS"_q).arg(escaped);
}

void ShowSocialLarpBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Social Spoofer (Ctrl+Shift+L)"_q));
		const auto &st = SocialLarp::Instance().state();
		const auto container = box->verticalLayout();

		const auto enabledCheck = box->addRow(
			object_ptr<Ui::Checkbox>(
				container,
				u"Enable Profile & Balance Spoofer"_q,
				st.enabled));

		const auto targetField = box->addRow(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				rpl::single(u"Spoof to @username (copies profile, pfp, phone if visible, gifts)"_q),
				st.targetUsername));

		const auto usernameField = box->addRow(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				rpl::single(u"Override @username"_q),
				st.customUsername));

		const auto phoneField = box->addRow(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				rpl::single(u"Override Phone (when visible)"_q),
				st.customPhone));

		const auto starsField = box->addRow(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				rpl::single(u"Override Star Balance (e.g. 50000)"_q),
				st.customStars >= 0 ? QString::number(st.customStars) : QString()));

		const auto walletField = box->addRow(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				rpl::single(u"Override @wallet Balance (e.g. $12,500.00)"_q),
				st.walletBalance));

		const auto giftTitleField = box->addRow(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				rpl::single(u"Add Gift to Profile (e.g. Plush Pepe #1234)"_q),
				QString()));

		box->addButton(rpl::single(u"Save & Apply"_q), [=] {
			auto next = SocialLarp::Instance().state();
			next.enabled = enabledCheck->checked();
			next.targetUsername = targetField->getLastText().trimmed();
			next.customUsername = usernameField->getLastText().trimmed().remove(u'@');
			next.customPhone = phoneField->getLastText().trimmed();

			bool ok = false;
			const auto starsVal = starsField->getLastText().trimmed().toLongLong(&ok);
			next.customStars = ok && starsVal >= 0 ? starsVal : -1;
			next.walletBalance = walletField->getLastText().trimmed();

			const auto newGift = giftTitleField->getLastText().trimmed();
			if (!newGift.isEmpty()) {
				next.addedGifts.push_back(SocialGift{
					.title = newGift,
					.stars = 500,
					.model = u"Collectible"_q,
					.backdrop = u"Midnight"_q,
					.unique = true,
				});
			}

			if (!next.targetUsername.isEmpty()) {
				const auto cleanTarget = next.targetUsername.startsWith(u'@')
					? next.targetUsername.mid(1)
					: next.targetUsername;
				if (const auto peer = controller->session().data().peerByUsername(cleanTarget)) {
					if (const auto user = peer->asUser()) {
						if (next.customUsername.isEmpty()) {
							next.customUsername = user->username();
						}
						if (next.customPhone.isEmpty() && !user->phone().isEmpty()) {
							next.customPhone = user->phone();
						}
					}
				}
			}

			SocialLarp::Instance().setState(next);
			if (next.enabled && next.customStars >= 0) {
				controller->session().credits().apply(Data::CreditsAmount(next.customStars));
			}
			box->closeBox();
			Ui::Toast::Show(u"Social Spoofer updated (tdata preserved)"_q);
		});

		box->addButton(rpl::single(u"Reset"_q), [=] {
			SocialLarp::Instance().reset();
			box->closeBox();
			Ui::Toast::Show(u"Social Spoofer reset to real data"_q);
		});

		box->addButton(rpl::single(u"Cancel"_q), [=] {
			box->closeBox();
		});
	}));
}

} // namespace Core
