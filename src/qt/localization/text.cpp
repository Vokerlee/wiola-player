/**
 * @file
 * @brief Coalesced Qt language events and receiver-owned rendering callbacks.
 * @author Roman Glaz
 * @copyright (c) 2026, <vokerlee@gmail.com>
 *
 * Wiola is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Wiola is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Wiola. If not, see <http://www.gnu.org/licenses/>.
 */

#include "text.hpp"

#include <QEvent>
#include <QThread>
#include <QTimer>

namespace wiola::gui {
namespace {

class TranslationUpdates final : public QObject {
    Q_OBJECT

public:
    explicit TranslationUpdates(QObject& application)
        : QObject{&application}
    {
        application.installEventFilter(this);
    }

signals:
    void changed();

private:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == QCoreApplication::instance() && event->type() == QEvent::LanguageChange &&
            !pending_) {
            pending_ = true;
            QTimer::singleShot(0, this, [this] {
                pending_ = false;
                emit changed();
            });
        }

        return false;
    }

    bool pending_{};
};

} // namespace

void Text::on_change(QObject& owner, std::function<void()> render)
{
    auto* application = QCoreApplication::instance();
    Q_ASSERT(application && owner.thread() == application->thread());
    Q_ASSERT(QThread::currentThread() == application->thread());
    auto* updates =
        application->findChild<TranslationUpdates*>(QString{}, Qt::FindDirectChildrenOnly);

    if (!updates)
        updates = new TranslationUpdates{*application};

    const QPointer<QObject> retained{&owner};
    render();

    if (retained)
        QObject::connect(updates, &TranslationUpdates::changed, retained.data(), std::move(render));
}

} // namespace wiola::gui

#include "text.moc"
