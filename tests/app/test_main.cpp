#include <catch2/catch_session.hpp>

#include <QCoreApplication>

#include "../support/QtTestSupport.hpp"

int main(int argc, char* argv[]) {
    QCoreApplication application(argc, argv);
    const wealthtracker::test::SettingsScope settings(QStringLiteral("WealthTrackerTests"),
                                                       QStringLiteral("App"));
    return Catch::Session().run(argc, argv);
}
