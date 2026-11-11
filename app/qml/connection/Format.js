// Formatting for the connection views. MIT.

// The time today, "yesterday", days within a week, else the user's short date.
function whenText(iso) {
    const time = new Date(iso)
    if (!iso || isNaN(time.getTime()))
        return ""
    const now = new Date()
    if (time.toDateString() === now.toDateString())
        return time.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    const today = new Date(now.getFullYear(), now.getMonth(), now.getDate())
    const day = new Date(time.getFullYear(), time.getMonth(), time.getDate())
    const days = Math.round((today - day) / 86400000)
    if (days === 1)
        return qsTr("yesterday")
    if (days > 1 && days < 7)
        return qsTr("%n day(s) ago", "", days)
    return time.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
}

// A failure short enough for a chip.
function shortError(text) {
    return text.length > 60 ? text.substring(0, 57) + "…" : text
}
