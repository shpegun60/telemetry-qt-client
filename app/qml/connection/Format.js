// Formatting for the connection views. MIT.

// The time today, "yesterday", else the date: short forms of the user's locale.
function whenText(iso) {
    const time = new Date(iso)
    if (!iso || isNaN(time.getTime()))
        return ""
    const now = new Date()
    if (time.toDateString() === now.toDateString())
        return time.toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
    const yesterday = new Date(now.getFullYear(), now.getMonth(), now.getDate() - 1)
    return time.toDateString() === yesterday.toDateString() ? qsTr("yesterday")
         : time.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
}

// A failure short enough for a chip.
function shortError(text) {
    return text.length > 60 ? text.substring(0, 57) + "…" : text
}
