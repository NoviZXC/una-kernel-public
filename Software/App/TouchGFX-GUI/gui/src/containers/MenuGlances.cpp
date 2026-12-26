#include <gui/containers/MenuGlances.hpp>
#include "gui/common/GuiLogger.hpp"
#include "Components/Shared/AppByName.hpp"
#include "Components/Shared/GlanceListOrder.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

MenuGlances::MenuGlances()
{

}

MenuGlances::~MenuGlances()
{
    clearGlanceControls();
}

void MenuGlances::initialize()
{
    MenuGlancesBase::initialize();

   // Default buttons state
    buttons.setL1(Buttons::NONE);
    buttons.setL2(Buttons::NONE);
    buttons.setR1(Buttons::NONE);
    buttons.setR2(Buttons::WHITE);

    wheel.setNumberOfItems(Id::COUNT);
    wheel.setCircular(false);
    sideBar.setCount(Id::COUNT);

    // Over the wheel: the names gliding in the bands.
    mOrbitFx.setPosition(GlanceOrbitFx::kX, GlanceOrbitFx::kY,
                         GlanceOrbitFx::kWidth, GlanceOrbitFx::kHeight);
    mOrbitFx.initialize();
    add(mOrbitFx);
}

bool MenuGlances::isScrolling() const
{
    return mOrbitFx.isRunning();
}

void MenuGlances::tickScrollFx()
{
    mOrbitFx.tick();

    // The push follows the names' steps, which only move on once a step has
    // been drawn, so the two are always on the same step.
    if (mPush.step != 0) {
        if (!mOrbitFx.isRunning()) {
            stopPush();     // the settled frame is the wheel's own
        } else if (mOrbitFx.getStep() != mPush.step) {
            layoutPush(mOrbitFx.getStep());
        }
    }
}

int MenuGlances::centreSlot(const MenuGlancesCenterItem& item)
{
    const int n = std::min<int>(wheelSelectedListItems.getNumberOfDrawables(), 2);
    for (int i = 0; i < n; ++i) {
        if (&wheelSelectedListItems[i] == &item) {
            return i;
        }
    }
    return -1;
}

void MenuGlances::startPush(int16_t fromRow, int8_t direction)
{
    stopPush();
    if (wheelSelectedListItems.getNumberOfDrawables() != 2) {
        return;
    }
    MenuGlancesCenterItem& a = wheelSelectedListItems[0];
    MenuGlancesCenterItem& b = wheelSelectedListItems[1];
    MenuGlancesCenterItem* in = (a.getY() == 0) ? &a : ((b.getY() == 0) ? &b : nullptr);
    MenuGlancesCenterItem* out = (in == &a) ? &b : &a;
    if (in == nullptr || out->getY() == 0 || !in->isVisible() || !out->isVisible() ||
        fromRow == wheel.getSelectedItem()) {
        return;
    }

    mPush.in = in;
    mPush.out = out;
    mPush.inRestY = in->getY();
    mPush.outRestY = out->getY();
    mPush.fromRow = fromRow;
    mPush.direction = (direction < 0) ? -1 : 1;
    fillCentreItem(*out, fromRow);
    layoutPush(1);
}

// The names' curve (GlanceOrbitFx::progress()): an ease-out, fast then
// slow, so the push settles. With the 60 px row the old glance is 33, then
// 53 px of the way out and the new one as far in, and both are in place on
// the settled frame (moves of 33, 20 and 7 px). Rounded as the names are, so
// the two meet the names at the row edges on every frame. The wheel's clip
// cuts both items to the centre row.
void MenuGlances::layoutPush(uint8_t step)
{
    if (mPush.in == nullptr) {
        return;
    }
    const int16_t h = mPush.in->getHeight();
    const int16_t shift = static_cast<int16_t>(std::lround(h * GlanceOrbitFx::progress(step)));
    if (mPush.direction > 0) {
        // The new glance comes from below: both move up.
        mPush.out->moveTo(0, static_cast<int16_t>(-shift));
        mPush.in->moveTo(0, static_cast<int16_t>(h - shift));
    } else {
        mPush.out->moveTo(0, shift);
        mPush.in->moveTo(0, static_cast<int16_t>(shift - h));
    }
    mPush.step = step;
}

void MenuGlances::stopPush()
{
    if (mPush.in == nullptr) {
        return;
    }
    MenuGlancesCenterItem& in = *mPush.in;
    MenuGlancesCenterItem& out = *mPush.out;
    const int16_t inY = mPush.inRestY;
    const int16_t outY = mPush.outRestY;
    mPush = Push{};

    in.moveTo(0, inY);
    out.moveTo(0, outY);
    // The spare back to its own row: the wheel's list fills an item only
    // when it brings it a new row, so it would otherwise show the old glance
    // when it next comes into view.
    const int slot = centreSlot(out);
    if (slot >= 0 && mCentreRow[slot] >= 0) {
        fillCentreItem(out, mCentreRow[slot]);
    }
}

void MenuGlances::loadOrbitNames(int16_t fromRow)
{
    const int16_t count = wheel.getNumberOfItems();
    for (int8_t k = -GlanceOrbitFx::kReach; k <= GlanceOrbitFx::kReach; ++k) {
        int16_t row = static_cast<int16_t>((fromRow + k) % count);
        if (row < 0) {
            row += count;
        }
        if (row == Id::NOTIFICATION) {
            mOrbitFx.setName(k, touchgfx::TypedText(T_TEXT_NOTIFICATIONS).getText());
        } else if (row == Id::SLEEP_HRV) {
            mOrbitFx.setName(k, "Sleep");
        } else if (row - Id::COUNT < static_cast<int16_t>(mWidgetsPool.size())) {
            mOrbitFx.setName(k, mWidgetsPool[row - Id::COUNT].altname);
        } else {
            mOrbitFx.setName(k, "");
        }
    }
}

void MenuGlances::setNotifications(uint32_t count, const std::shared_ptr<PhoneNotification> &latest)
{
    mNotifCount = count;
    mNotifLatest = latest;
    update();
}

void MenuGlances::updAppList(const App::GlanceListRef &list)
{
    // Not in the middle of a scroll: changing the rows under a moving wheel
    // would land it somewhere the user did not ask for. The newest list waits
    // for the wheel to settle (applyPendingList()); older ones are dropped.
    // The same during a scroll transition: the item under it must not change.
    if (isScrolling()) {
        mPendingList = list;
        mHasPendingList = true;
        return;
    }
    mHasPendingList = false;
    mPendingList.reset();
    applyList(list);
}

void MenuGlances::applyPendingList()
{
    if (!mHasPendingList || isScrolling()) {
        return;
    }
    mHasPendingList = false;
    const App::GlanceListRef list = std::move(mPendingList);
    applyList(list);
}

void MenuGlances::applyList(const App::GlanceListRef &list)
{
    // What is on screen now, by identity, before the rows change under it.
    const int16_t oldRow = wheel.getSelectedItem();
    const uint32_t shownId = getSelectedGlance();
    const int16_t oldCount = wheel.getNumberOfItems();

    if (!reconcileGlanceControls(list.get())) {
        // No memory for the rows: the screen keeps the list it shows, and
        // the next list tries again.
        LOG_WARNING("Glance list of %u not shown: no memory for its rows\n",
                    static_cast<unsigned>(App::GlanceListOrder::Count(list.get())));
        return;
    }
    mList = list;
    const App::GlanceList *items = mList.get();

    // While no centre item holds a control (reconcileGlanceControls() emptied
    // them): this deletes the controls an app no longer sends, and the wheel
    // fills its centre items again as soon as it moves or changes length.
    if (items != nullptr) {
        updateGlanceControls(*items);
    }

    const int16_t count = static_cast<int16_t>(Id::COUNT + App::GlanceListOrder::Count(items));
    if (count != oldCount) {
        // Circular first: setNumberOfItems() moves a wheel that is not.
        wheel.setCircular(count >= 2);
        wheel.setNumberOfItems(count);
        sideBar.setCount(count);
    }

    // The same item, wherever it now is; or the item asked for by
    // selectGlance(), the first time a list has it.
    int16_t row = keepRow(items, shownId, oldRow);
    if (mWantedId != kNoWantedId) {
        const int16_t wanted = findRow(items, mWantedId);
        if (wanted >= 0) {
            row = wanted;
            mWantedId = kNoWantedId;
        }
    }
    if (row != wheel.getSelectedItem()) {
        wheel.animateToItem(row, 0);
    }
    sideBar.setActiveId(row);

    update();
}

int16_t MenuGlances::findRow(const App::GlanceList *list, uint32_t id) const
{
    if (id == kSleepHrvId) {
        return Id::SLEEP_HRV;
    }
    const int16_t row = App::GlanceListOrder::FindRow(list, id);
    return (row > 0) ? static_cast<int16_t>(row + Id::COUNT - 1) : row;
}

int16_t MenuGlances::keepRow(const App::GlanceList *list, uint32_t id, int16_t oldRow) const
{
    const int16_t row = findRow(list, id);
    if (row >= 0) {
        return row;
    }
    // The item has gone: the same place, clamped to the rows there now.
    const int16_t last = static_cast<int16_t>(Id::COUNT + App::GlanceListOrder::Count(list) - 1);
    return (oldRow < 0) ? 0 : ((oldRow > last) ? last : oldRow);
}

uint32_t MenuGlances::idAtRow(const App::GlanceList *list, int16_t row) const
{
    if (row == Id::SLEEP_HRV) {
        return kSleepHrvId;
    }
    return App::GlanceListOrder::IdAtRow(list, (row < Id::COUNT) ? int16_t {0}
                                                : static_cast<int16_t>(row - Id::COUNT + 1));
}

void MenuGlances::selectGlance(uint32_t id)
{
    const int16_t row = findRow(mList.get(), id);
    if (row < 0) {
        // Not listed yet: taken up by the first list that has it.
        mWantedId = id;
        return;
    }
    mWantedId = kNoWantedId;
    if (row != wheel.getSelectedItem()) {
        // A jump puts the wheel's centre items back in place: a push under
        // way ends first, so its spare is given back its row.
        stopPush();
        wheel.animateToItem(row, 0);
    }
    sideBar.setActiveId(row);
    update();
}

uint32_t MenuGlances::getSelectedGlance()
{
    return idAtRow(mList.get(), wheel.getSelectedItem());
}

uint32_t MenuGlances::getGlanceToRemember()
{
    // Still waiting for a list that has it: the user has not moved, so it is
    // still the glance to come back to.
    return (mWantedId != kNoWantedId) ? mWantedId : getSelectedGlance();
}


int16_t MenuGlances::getNumberOfItems()
{
    return wheel.getNumberOfItems();
}

void MenuGlances::selectNext()
{
    scrollBy(1);
}

void MenuGlances::selectPrev()
{
    scrollBy(-1);
}

void MenuGlances::scrollBy(int8_t direction)
{
    if (wheel.getNumberOfItems() <= 1) {
        return;
    }

    // The user's choice now: an item still waiting to be restored is not.
    mWantedId = kNoWantedId;

    const int16_t from = wheel.getSelectedItem();
    const int16_t p = from + direction;

    // The wheel jumps, so only whole items are ever drawn under the names. A
    // press while a scroll is still on screen gets no motion at all, only
    // the next item drawn clean: fast presses go item to clean item, never
    // through a half-drawn one. The push is cut with the names.
    const bool cut = mOrbitFx.isRunning();
    stopPush();
    if (cut) {
        mOrbitFx.cancel();
        sideBar.animateToId(p, 0);
    } else {
        loadOrbitNames(from);
        mOrbitFx.start(direction);
        sideBar.animateToId(p, mOrbitFx.getSteps());
    }
    wheel.animateToItem(p, 0);
    update();
    if (!cut) {
        startPush(from, direction);
    }
}

void MenuGlances::selectItem(int16_t itemIndex)
{
    if (wheel.getNumberOfItems() <= 1) {
        return;
    }

    stopPush();
    mOrbitFx.cancel();
    wheel.animateToItem(itemIndex, 0);
    sideBar.setActiveId(wheel.getSelectedItem());

    update();
}

uint16_t MenuGlances::getSelectedItem()
{
    return wheel.getSelectedItem();
}

bool MenuGlances::isNotificationSelected()
{
    return wheel.getSelectedItem() == Id::NOTIFICATION;
}

void MenuGlances::setSleepHrv(uint16_t msX10, uint8_t valid, uint16_t asleepMin)
{
    if (msX10 == mHrvMsX10 && valid == mHrvValid && asleepMin == mAsleepMin) {
        return;
    }
    mHrvMsX10 = msX10;
    mHrvValid = valid;
    mAsleepMin = asleepMin;
    update();
}

MenuGlances::Kind MenuGlances::selectedKind()
{
    const int16_t sel = static_cast<int16_t>(wheel.getSelectedItem());
    if (sel == Id::NOTIFICATION) {
        return Kind::NOTIFICATION;
    }
    if (sel == Id::SLEEP_HRV) {
        return Kind::SLEEP_HRV;
    }
    if (isHeartRateSelected()) {
        return Kind::HEART_RATE;
    }
    const int16_t index = static_cast<int16_t>(sel - Id::COUNT);
    if (index < 0 || index >= static_cast<int16_t>(mWidgetsPool.size())) {
        return Kind::NONE;
    }
    char low[App::kNameLen]{};
    const char *name = mWidgetsPool[index].altname;
    for (size_t i = 0; i + 1 < sizeof(low) && name[i]; i++) {
        const char c = name[i];
        low[i] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    if (std::strstr(low, "step")) {
        return Kind::STEPS;
    }
    if (std::strstr(low, "activ")) {
        return Kind::ACTIVITY;
    }
    if (std::strstr(low, "batt")) {
        return Kind::BATTERY;
    }
    if (selectedAppPid() != 0) {
        return Kind::APP;
    }
    return Kind::NONE;
}

void MenuGlances::setUtilityApps(const std::shared_ptr<std::vector<App::Item>> &apps)
{
    mUtilityApps = apps;
    // The button only: the rows do not depend on it, and refilling them here
    // could land in the middle of a scroll.
    updateR1();
}

uint32_t MenuGlances::selectedAppPid()
{
    const int16_t i = static_cast<int16_t>(wheel.getSelectedItem() - Id::COUNT);
    if (mUtilityApps == nullptr || i < 0 || i >= static_cast<int16_t>(mWidgetsPool.size())) {
        return 0;
    }
    return App::FindGuiPidByName(*mUtilityApps, mWidgetsPool[i].altname);
}

bool MenuGlances::isHeartRateSelected()
{
    const int16_t index = static_cast<int16_t>(wheel.getSelectedItem()) - Id::COUNT;
    if (index < 0 || index >= static_cast<int16_t>(mWidgetsPool.size())) {
        return false;
    }
    const char *name = mWidgetsPool[index].altname;
    return std::strstr(name, "HR") != nullptr || std::strstr(name, "Heart") != nullptr;
}

void MenuGlances::selectNextLastActivity()
{

}

void MenuGlances::wheelUpdateItem(MenuGlancesItem &item, int16_t itemIndex)
{
    if (itemIndex == Id::NOTIFICATION) {
        item.setName(T_TEXT_NOTIFICATIONS);
        return;
    }
    if (itemIndex == Id::SLEEP_HRV) {
        item.setName("Sleep");
        return;
    }

    if (itemIndex < Id::COUNT) {
        return; // must be handled above
    }
    itemIndex -= Id::COUNT;

    // Use alternative name for glance
    if (mWidgetsPool.empty() || itemIndex >= static_cast<int16_t>(mWidgetsPool.size())) {
        return;
    }

    DrawableGlanceData& glance = mWidgetsPool[itemIndex];
    item.setName(glance.altname);

}

void MenuGlances::wheelUpdateCenterItem(MenuGlancesCenterItem &item, int16_t itemIndex)
{
    const int slot = centreSlot(item);
    if (slot >= 0) {
        mCentreRow[slot] = itemIndex;
    }
    // During a push the spare shows the old glance, whatever row the wheel's
    // list has for it (a new notification count refills every item).
    if (mPush.out == &item) {
        itemIndex = mPush.fromRow;
    }
    fillCentreItem(item, itemIndex);
}

void MenuGlances::fillCentreItem(MenuGlancesCenterItem &item, int16_t itemIndex)
{
    item.removeAll();

    if (itemIndex == Id::NOTIFICATION) {
        item.setNotifications(mNotifCount, mNotifLatest);
    } else if (itemIndex == Id::SLEEP_HRV) {
        item.setSleepHrv(mHrvMsX10, mHrvValid, mAsleepMin);
    } else if (itemIndex >= Id::COUNT &&
               itemIndex - Id::COUNT < static_cast<int16_t>(mWidgetsPool.size())) {
        for (DrawableGlanceData::ControlMapItem& mapItem : mWidgetsPool[itemIndex - Id::COUNT].controlMap) {
            // A drawable can be in one container only. The two centre items
            // never show the same row, but if they ever did the other would
            // keep it rather than the lists of both being broken.
            if (mapItem.d->getParent() != nullptr) {
                continue;
            }
            item.add(*mapItem.d);
        }
    }

    item.invalidate();
}

void MenuGlances::updateR1()
{
    if (selectedKind() != Kind::NONE) {
        buttons.setR1(Buttons::AMBER);
    } else {
        buttons.setR1(Buttons::NONE);
    }
}

void MenuGlances::update()
{
    updateR1();

    for (int i = 0; i < wheel.getNumberOfItems(); i++) {
        wheel.itemChanged(i);
    }

    wheel.invalidate();
}

void MenuGlances::clearGlanceControls()
{
    // 1) Ensure containers don't hold references to these drawables:
    // For each center item in your wheel/selected list, remove children.
    // You need access to those center item instances; e.g.:
    for (int i = 0; i < wheelSelectedListItems.getNumberOfDrawables(); ++i) {
        MenuGlancesCenterItem* center = static_cast<MenuGlancesCenterItem*>(
            wheelSelectedListItems.getDrawable(i));
        if (center) {
            center->removeAll();
        }
    }

    // 2) Now delete owned drawables
    for (auto& glance : mWidgetsPool) {
        for (DrawableGlanceData::ControlMapItem &item : glance.controlMap) {
            delete item.d;
            item.d = nullptr;
        }
        glance.controlMap.clear();
    }
    mWidgetsPool.clear();
}

bool MenuGlances::reconcileGlanceControls(const App::GlanceList *list)
{
    const size_t n = App::GlanceListOrder::Count(list);

    // Rows in the new list's order. A row whose app is still listed keeps its
    // drawables, so a list that only adds or drops one glance rebuilds none
    // of the others. Every entry gets a row, an empty one included: the
    // kernel lists a glance by name alone while its app starts. Controls are
    // made or brought up to date afterwards, by updateGlanceControls().
    // Both arrays are taken before anything changes, so a list there is no
    // memory for leaves the rows as they were.
    App::NothrowVec<DrawableGlanceData> rows;
    App::NothrowVec<uint8_t> taken;
    if (!rows.reserve(n) || !taken.reserve(mWidgetsPool.size())) {
        return false;
    }
    for (size_t j = 0; j < mWidgetsPool.size(); ++j) {
        taken.push_back(0);     // within the room reserved: cannot fail
    }

    // Nothing may still show a drawable that is about to go; update() puts
    // back the ones that stay.
    for (int i = 0; i < wheelSelectedListItems.getNumberOfDrawables(); ++i) {
        MenuGlancesCenterItem* center = static_cast<MenuGlancesCenterItem*>(
            wheelSelectedListItems.getDrawable(i));
        if (center) {
            center->removeAll();
        }
    }

    const auto sameApp = [](const DrawableGlanceData &row, const App::GlanceEntry &g) {
        return (row.pid != 0 || g.pid() != 0) ? row.pid == g.pid()
                                              : std::strncmp(row.altname, g.name(), sizeof(row.altname)) == 0;
    };

    for (size_t i = 0; i < n; ++i) {
        const App::GlanceEntry &g = (*list)[i];
        size_t j = 0;
        while (j < mWidgetsPool.size() && (taken[j] || !sameApp(mWidgetsPool[j], g))) {
            ++j;
        }
        if (j < mWidgetsPool.size()) {
            taken[j] = 1;
            rows.emplace_back(std::move(mWidgetsPool[j]));
        } else {
            DrawableGlanceData *row = rows.emplace_back();
            row->pid = g.pid();
            snprintf(row->altname, sizeof(row->altname), "%s", g.name());
        }
    }

    // The apps no longer listed.
    for (size_t j = 0; j < mWidgetsPool.size(); ++j) {
        if (taken[j]) {
            continue;
        }
        for (DrawableGlanceData::ControlMapItem &item : mWidgetsPool[j].controlMap) {
            delete item.d;
            item.d = nullptr;
        }
    }
    mWidgetsPool = std::move(rows);
    return true;
}

void MenuGlances::updateGlanceControls(const App::GlanceList &list)
{
    if (mWidgetsPool.size() != list.size()) {
        return;
    }

    for (size_t i = 0; i < list.size(); i++) {
        const App::GlanceEntryRef &entry = list.ref(i);
        const App::GlanceEntry &ctrls = *entry;
        DrawableGlanceData &existGlance = mWidgetsPool[i];

        for (uint8_t c = 0; c < ctrls.count(); c++) {
            const GlanceControl_t &ctrl = ctrls.ctrl(c);
            auto it = std::find_if(existGlance.controlMap.begin(), existGlance.controlMap.end(),
                [&](const DrawableGlanceData::ControlMapItem& item) {
                    return item.id == ctrl.id;
                });

            if (it != existGlance.controlMap.end() && it->type != ctrl.type) {
                // The same id, now another kind of control: its drawable is
                // of the wrong class for it, so it is made again. No centre
                // item holds it here (applyList() emptied them).
                Drawable* drawable = create(ctrl, entry);
                if (drawable == nullptr) {
                    LOG_WARNING("Glance %s: a control left out, no memory\n", existGlance.altname);
                    delete it->d;
                    existGlance.controlMap.erase(it);
                    continue;
                }
                delete it->d;
                it->d = drawable;
                it->type = ctrl.type;
                // As for every control made: update() also applies its
                // visibility.
                update(ctrl, drawable, entry);
            } else if (it != existGlance.controlMap.end()) {
                update(ctrl, it->d, entry);
            } else {
                // A control this row has not had yet: a glance listed by name
                // alone while its app started gets its controls here, when it
                // first reports, in a list the same length as the last.
                Drawable* drawable = create(ctrl, entry);
                if (drawable) {
                    DrawableGlanceData::ControlMapItem item{};
                    item.id = ctrl.id;
                    item.d = drawable;
                    item.type = ctrl.type;
                    if (!existGlance.controlMap.push_back(item)) {
                        // No room to keep it: shown without this control.
                        delete drawable;
                        LOG_WARNING("Glance %s: a control left out, no memory\n", existGlance.altname);
                        continue;
                    }

                    // As for every control made: update() also applies its
                    // visibility.
                    update(ctrl, drawable, entry);
                } else {
                    LOG_WARNING("Glance %s: a control left out, no memory\n", existGlance.altname);
                }
            }
        }
        // Controls the app no longer sends.
        for (auto it = existGlance.controlMap.begin(); it != existGlance.controlMap.end();) {
            const uint32_t id = it->id;
            const bool sent = std::any_of(ctrls.ctrls(), ctrls.ctrls() + ctrls.count(),
                [id](const GlanceControl_t &c) { return c.id == id; });
            if (sent) {
                ++it;
            } else {
                delete it->d;
                it = existGlance.controlMap.erase(it);
            }
        }
    }
}

Drawable* MenuGlances::create(const GlanceControl_t& ctrl, const App::GlanceEntryRef& entry)
{
    switch (ctrl.type) {
    case GlanceType_t::GLANCE_TYPE_TEXT:
    {
        TextDrawable* w = new (std::nothrow)TextDrawable(ctrl.payload.text.pos.x, 
                                           ctrl.payload.text.pos.y,
                                           ctrl.payload.text.size.w,
                                           ctrl.payload.text.size.h,
                                           GlanceColorToRGB(ctrl.payload.text.color), 
                                           ctrl.payload.text.str,
                                           GlanceTextToTypedText(ctrl.payload.text.font, ctrl.payload.text.align));
        return w;
    } break;
    case GlanceType_t::GLANCE_TYPE_IMAGE:
    {
        ImageDrawable* w = new (std::nothrow)ImageDrawable(ctrl.payload.image.pos.x,
                                             ctrl.payload.image.pos.y, 
                                             ctrl.payload.image.size.w, 
                                             ctrl.payload.image.size.h, 
                                             ctrl.payload.image.buff,
                                             entry);
        return w;
    } break;
    case GlanceType_t::GLANCE_TYPE_RECT:
    {
        BoxDrawable* w = new (std::nothrow)BoxDrawable(ctrl.payload.rect.pos.x,
                                         ctrl.payload.rect.pos.y,
                                         ctrl.payload.rect.size.w, 
                                         ctrl.payload.rect.size.h,
                                         GlanceColorToRGB(ctrl.payload.rect.color),
                                         GlanceColorToRGB(ctrl.payload.rect.bgColor));
        return w;
    } break;
    case GlanceType_t::GLANCE_TYPE_LINE:
    {
        LineDrawable* w = new (std::nothrow)LineDrawable(ctrl.payload.line.start.x,
                                           ctrl.payload.line.start.y,
                                           ctrl.payload.line.stop.x,
                                           ctrl.payload.line.stop.y,
                                           GlanceColorToRGB(ctrl.payload.line.color));
        return w;
    } break;
    default:
        break;
    }

    return nullptr;
}

void MenuGlances::update(const GlanceControl_t& ctrl, Drawable* d, const App::GlanceEntryRef& entry)
{
    switch (ctrl.type) {

    case GlanceType_t::GLANCE_TYPE_TEXT:
    {
        TextDrawable& w = *(reinterpret_cast<TextDrawable*>(d));
        w.update(ctrl.payload.text.pos.x,
                 ctrl.payload.text.pos.y,
                 ctrl.payload.text.size.w,
                 ctrl.payload.text.size.h,
                 GlanceColorToRGB(ctrl.payload.text.color),
                 ctrl.payload.text.str,
                 GlanceTextToTypedText(ctrl.payload.text.font, ctrl.payload.text.align));
    } break;

    case GlanceType_t::GLANCE_TYPE_IMAGE:
    {
        ImageDrawable& w = *(reinterpret_cast<ImageDrawable*>(d));

        // No bitmap: the last try found no free bitmap slot, so try again,
        // even for the same pixels.
        const bool shouldBeUpdated = w.id == BITMAP_INVALID ||
                                     w.getHeight() != ctrl.payload.image.size.h ||
                                     w.getWidth()  != ctrl.payload.image.size.w ||
                                     w.getPixels() != ctrl.payload.image.buff;

        if (shouldBeUpdated) {
            w.update(ctrl.payload.image.pos.x,
                     ctrl.payload.image.pos.y,
                     ctrl.payload.image.size.w,
                     ctrl.payload.image.size.h,
                     ctrl.payload.image.buff,
                     entry);
        } else {
            // The same shared pixels, in a newer entry: hold that one.
            w.setOwner(entry);
            w.setXY(ctrl.payload.image.pos.x, ctrl.payload.image.pos.y);
            w.invalidate();
        }
    } break;

    case GlanceType_t::GLANCE_TYPE_RECT:
    {
        BoxDrawable& w = *(reinterpret_cast<BoxDrawable*>(d));
        w.update(ctrl.payload.rect.pos.x,
                 ctrl.payload.rect.pos.y,
                 ctrl.payload.rect.size.w,
                 ctrl.payload.rect.size.h,
                 GlanceColorToRGB(ctrl.payload.rect.color),
                 GlanceColorToRGB(ctrl.payload.rect.bgColor));
    } break;

    case GlanceType_t::GLANCE_TYPE_LINE:
    {
        LineDrawable& w = *(reinterpret_cast<LineDrawable*>(d));
        w.update(ctrl.payload.line.start.x,
                 ctrl.payload.line.start.y,
                 ctrl.payload.line.stop.x,
                 ctrl.payload.line.stop.y,
                 GlanceColorToRGB(ctrl.payload.line.color));
    } break;

    default: return;
    }

    if (d->isVisible() != ctrl.visible) {
        d->setVisible(ctrl.visible);
        d->invalidate();
    }
}

touchgfx::colortype MenuGlances::GlanceColorToRGB(uint8_t color) const
{
    uint8_t r = (color >> 4) << 6;
    uint8_t g = ((color >> 2) & 0x03) << 6;
    uint8_t b = (color & 0x03) << 6;

    return (static_cast<uint32_t>(r) << 16) |
        (static_cast<uint32_t>(g) << 8) |
        (static_cast<uint32_t>(b));
}

const touchgfx::TypedText MenuGlances::GlanceTextToTypedText(uint8_t font, uint8_t align) const
{
    constexpr TEXTS lut[GLANCE_FONTS_COUNT]
    {
        T_TMP_REGULAR_18,
        T_TMP_MEDIUM_10,
        T_TMP_MEDIUM_18,
        T_TMP_MEDIUM_25,
        T_TMP_SEMIBOLD_18,
        T_TMP_SEMIBOLD_20,
        T_TMP_SEMIBOLD_25,
        T_TMP_SEMIBOLD_30,
        T_TMP_SEMIBOLD_35,
        T_TMP_ITALIC_18,
        T_TMP_ITALIC_20,
    };

    constexpr TEXTS lutr[GLANCE_FONTS_COUNT]
    {
        T_TMP_REGULAR_18_R,
        T_TMP_MEDIUM_10_R,
        T_TMP_MEDIUM_18_R,
        T_TMP_MEDIUM_25_R,
        T_TMP_SEMIBOLD_18_R,
        T_TMP_SEMIBOLD_20_R,
        T_TMP_SEMIBOLD_25_R,
        T_TMP_SEMIBOLD_30_R,
        T_TMP_SEMIBOLD_35_R,
        T_TMP_ITALIC_18_R,
        T_TMP_ITALIC_20_R,
    };

    constexpr TEXTS lutl[GLANCE_FONTS_COUNT]
    {
        T_TMP_REGULAR_18_L,
        T_TMP_MEDIUM_10_L,
        T_TMP_MEDIUM_18_L,
        T_TMP_MEDIUM_25_L,
        T_TMP_SEMIBOLD_18_L,
        T_TMP_SEMIBOLD_20_L,
        T_TMP_SEMIBOLD_25_L,
        T_TMP_SEMIBOLD_30_L,
        T_TMP_SEMIBOLD_35_L,
        T_TMP_ITALIC_18_L,
        T_TMP_ITALIC_20_L,
    };

    switch (align) {
    case GLANCE_ALIGN_H_LEFT:
        return touchgfx::TypedText(lutl[font]);
    case GLANCE_ALIGN_H_CENTER: 
        return touchgfx::TypedText(lut[font]);
    case GLANCE_ALIGN_H_RIGHT: 
        return touchgfx::TypedText(lutr[font]);
    default:
        return touchgfx::TypedText(lut[0]);
    }
}
