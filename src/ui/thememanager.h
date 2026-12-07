#pragma once

#include <QString>

// Switches the application between the platform look and built-in light and
// dark themes (Fusion style with a matching palette).
class ThemeManager
{
public:
    enum class Theme { System, Light, Dark };

    static void apply(Theme theme);
    static Theme fromString(const QString &name);
    static QString toString(Theme theme);
};
