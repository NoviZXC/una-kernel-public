/**
 * Host unit tests for App::FindGuiPidByName -- which app R1 opens from a
 * glance.
 */

#include <cstdint>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "Components/Shared/AppByName.hpp"

namespace {

App::Item Named(const char *name, uint32_t pidGUI)
{
    App::Item app;
    std::snprintf(app.name, sizeof(app.name), "%s", name);
    app.pidGUI = pidGUI;
    return app;
}

TEST(AppByName, FindsTheAppWhereverItIsInTheList)
{
    EXPECT_EQ(App::FindGuiPidByName({ Named("Agenda", 11), Named("Compass", 22) }, "Agenda"), 11u);
    EXPECT_EQ(App::FindGuiPidByName({ Named("Compass", 22), Named("Agenda", 11) }, "Agenda"), 11u);
}

TEST(AppByName, NoneWithoutAnAppOfTheName)
{
    EXPECT_EQ(App::FindGuiPidByName({}, "Agenda"), 0u);
    EXPECT_EQ(App::FindGuiPidByName({ Named("Compass", 22) }, "Agenda"), 0u);
}

TEST(AppByName, TheWholeNameHasToMatch)
{
    const std::vector<App::Item> apps { Named("Agenda", 11) };
    EXPECT_EQ(App::FindGuiPidByName(apps, "Agen"), 0u);
    EXPECT_EQ(App::FindGuiPidByName(apps, "Agenda 2"), 0u);
    EXPECT_EQ(App::FindGuiPidByName(apps, "agenda"), 0u);
}

TEST(AppByName, ALongestNameMatches)
{
    const char *name = "123456789012345";   // kNameLen less its terminator
    EXPECT_EQ(App::FindGuiPidByName({ Named(name, 11) }, name), 11u);
}

TEST(AppByName, AnEmptyNameMatchesNothing)
{
    EXPECT_EQ(App::FindGuiPidByName({ Named("", 11) }, ""), 0u);
    EXPECT_EQ(App::FindGuiPidByName({ Named("", 11) }, nullptr), 0u);
}

TEST(AppByName, AnAppWithoutAGuiCannotBeOpened)
{
    EXPECT_EQ(App::FindGuiPidByName({ Named("Agenda", 0) }, "Agenda"), 0u);
    EXPECT_EQ(App::FindGuiPidByName({ Named("Agenda", 0), Named("Agenda", 11) }, "Agenda"), 11u);
}

TEST(AppByName, TwoAppsOfOneNameOpenNeither)
{
    EXPECT_EQ(App::FindGuiPidByName({ Named("Agenda", 11), Named("Agenda", 22) }, "Agenda"), 0u);
}

} // namespace
