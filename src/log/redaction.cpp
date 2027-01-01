#include "redaction.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QStringView>
#include <algorithm>
#include <filesystem>
#include <system_error>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace smartflow::log
{
namespace
{
constexpr QLatin1StringView hiddenHome{"~"};
constexpr QLatin1StringView hiddenSecret{"***"};
// The value of these headers has several words.
constexpr QLatin1StringView headerNames[]{QLatin1StringView{"authorization"}, QLatin1StringView{"cookie"}};
constexpr QLatin1StringView secretNames[]{
    QLatin1StringView{"accesskey"},  QLatin1StringView{"apikey"},      QLatin1StringView{"bearer"},
    QLatin1StringView{"credential"}, QLatin1StringView{"credentials"}, QLatin1StringView{"passphrase"},
    QLatin1StringView{"passwd"},     QLatin1StringView{"password"},    QLatin1StringView{"privatekey"},
    QLatin1StringView{"pwd"},        QLatin1StringView{"secret"},      QLatin1StringView{"signature"},
    QLatin1StringView{"token"}};
// These also end normal words, as in "compass" and "design".
constexpr QLatin1StringView shortSecretNames[]{QLatin1StringView{"pass"}, QLatin1StringView{"sig"}};

/// @brief The characters to replace, from start up to end. Empty when there is nothing to hide.
struct Range
{
    qsizetype start{0};
    qsizetype end{0};

    bool isEmpty() const
    {
        return start == end;
    }
};

// A null character outside of the text, so that callers can look around freely.
QChar charAt(QStringView text, qsizetype position)
{
    if (position < 0 || position >= text.size())
        return {};
    return text[position];
}

bool isSlash(QChar c)
{
    return c == u'/' || c == u'\\';
}

bool isHorizontalSpace(QChar c)
{
    return c == u' ' || c == u'\t';
}

bool isQuote(QChar c)
{
    return c == u'"' || c == u'\'';
}

bool isOpeningBracket(QChar c)
{
    return c == u'(' || c == u'[' || c == u'{';
}

bool isNamePart(QChar c)
{
    return c.isLetterOrNumber() || c == u'_' || c == u'-';
}

bool isSameInPath(QChar a, QChar b)
{
#ifdef Q_OS_WIN
    return a == b || a.toCaseFolded() == b.toCaseFolded();
#else
    return a == b;
#endif
}

Range homeAt(QStringView text, qsizetype start, QStringView home)
{
    qsizetype at{start};
    for (const QChar expected : home)
    {
        if (expected == u'/')
        {
            if (!isSlash(charAt(text, at)))
                return {};
            while (isSlash(charAt(text, at))) // there are more in escaped text and network paths
                ++at;
        }
        else
        {
            if (!isSameInPath(charAt(text, at), expected))
                return {};
            ++at;
        }
    }
    // "ann.old" is another folder, but the dot in "ann." ends a sentence. "ANN~1" is the short form of another name.
    const QChar next{charAt(text, at)};
    if (isNamePart(next) || next == u'~' || (next == u'.' && isNamePart(charAt(text, at + 1))))
        return {};
    // "/mnt/home/ann" is another folder too. Nothing comes before a drive, so what is there is other text.
    if (home[0] == u'/' && isNamePart(charAt(text, start - 1)))
        return {};
    return {start, at};
}

// Compares without "_", "-" and spaces, so that "api key", "API_KEY" and "myApiKey" all end with "apikey".
bool endsWithName(QStringView text, QLatin1StringView name)
{
    qsizetype at{text.size()};
    for (qsizetype i{name.size() - 1}; i >= 0; --i)
    {
        do
            --at;
        while (charAt(text, at) == u'_' || charAt(text, at) == u'-' || charAt(text, at) == u' ');
        if (charAt(text, at).toLower() != name[i])
            return false;
    }
    return true;
}

bool endsWithHeaderName(QStringView text)
{
    return std::any_of(std::begin(headerNames), std::end(headerNames),
                       [text](QLatin1StringView name) { return endsWithName(text, name); });
}

// With canEndSentence, a short name after another word is not a name, as in "3 tests pass: ok".
bool endsWithShortName(QStringView text, bool canEndSentence)
{
    for (const QLatin1StringView name : shortSecretNames)
    {
        if (!text.endsWith(name, Qt::CaseInsensitive))
            continue;
        qsizetype before{text.size() - name.size() - 1};
        while (canEndSentence && charAt(text, before) == u' ')
            --before;
        return !charAt(text, before).isLetterOrNumber();
    }
    return false;
}

bool endsWithSecretName(QStringView text, bool canEndSentence)
{
    return std::any_of(std::begin(secretNames), std::end(secretNames),
                       [text](QLatin1StringView name) { return endsWithName(text, name); }) ||
           endsWithHeaderName(text) || endsWithShortName(text, canEndSentence);
}

QStringView nameBeforeSeparator(QStringView text, qsizetype separator)
{
    qsizetype end{separator};
    while (isHorizontalSpace(charAt(text, end - 1)) || charAt(text, end - 1) == u'\\' || isQuote(charAt(text, end - 1)))
        --end;
    return text.left(end);
}

bool startsUrl(QStringView text, qsizetype colon)
{
    return charAt(text, colon + 1) == u'/' && charAt(text, colon + 2) == u'/';
}

bool isNameValueSeparator(QStringView text, qsizetype at)
{
    const QChar c{text[at]};
    return c == u'=' ||
           (c == u':' && charAt(text, at - 1) != u':' && charAt(text, at + 1) != u':' && !startsUrl(text, at));
}

bool isSecretAssignment(QStringView text, qsizetype at)
{
    return isNameValueSeparator(text, at) && endsWithSecretName(nameBeforeSeparator(text, at), text[at] != u'=');
}

// Whether another name=value starts here, as after the comma in "token=a, run=5".
bool isNextName(QStringView text, qsizetype at)
{
    const auto skipQuotes{[&]
                          {
                              while (isQuote(charAt(text, at)) || charAt(text, at) == u'\\')
                                  ++at;
                          }};
    while (charAt(text, at) == u' ')
        ++at;
    skipQuotes();
    const qsizetype name{at};
    while (isNamePart(charAt(text, at)))
        ++at;
    if (at == name)
        return false;
    skipQuotes();
    return charAt(text, at) == u'=' || charAt(text, at) == u':';
}

qsizetype lineEnd(QStringView text, qsizetype at)
{
    const qsizetype end{text.indexOf(u'\n', at)};
    return end < 0 ? text.size() : end;
}

qsizetype plainValueEnd(QStringView text, qsizetype at)
{
    for (; at < text.size(); ++at)
    {
        const QChar c{text[at]};
        if (c.isSpace() || (isQuote(c) && !isNamePart(charAt(text, at + 1))))
            return at;
        if ((c == u',' || c == u';' || c == u'&') && isNextName(text, at + 1))
            return at;
    }
    return at;
}

// A quote with more backslashes in front of it than the opening one is part of the value.
qsizetype quotedValueEnd(QStringView text, qsizetype at, QChar quote, qsizetype openingBackslashes)
{
    qsizetype backslashes{0};
    for (; at < text.size(); ++at)
    {
        if (text[at] == quote && backslashes <= openingBackslashes)
            return at - backslashes;
        if (text[at] == u'\\')
            ++backslashes;
        else
            backslashes = 0;
    }
    return at;
}

// The end of a value that can have brackets, such as QVariant(QString, "a b"). What is inside of them belongs to it.
qsizetype bracketValueEnd(QStringView text, qsizetype at)
{
    qsizetype depth{0};
    for (; at < text.size(); ++at)
    {
        const QChar c{text[at]};
        const bool isClosing{c == u')' || c == u']' || c == u'}'};
        if (depth == 0 && (isClosing || isQuote(c) || c == u',' || c.isSpace()))
            return at;
        if (isClosing)
            --depth;
        else if (isOpeningBracket(c))
            ++depth;
        else if (isQuote(c))
        {
            qsizetype backslashes{0};
            while (charAt(text, at - backslashes - 1) == u'\\')
                ++backslashes;
            at = quotedValueEnd(text, at + 1, c, backslashes) + backslashes; // the closing quote
        }
    }
    return text.size();
}

// As in [1, 2], {"a": 1} and QVariant(QString, "a b").
bool startsWithBracket(QStringView text, qsizetype at)
{
    while (isNamePart(charAt(text, at)) || charAt(text, at) == u':')
        ++at;
    return isOpeningBracket(charAt(text, at));
}

qsizetype valueStartAfterSeparator(QStringView text, qsizetype separator)
{
    qsizetype start{separator + 1};
    while (isHorizontalSpace(charAt(text, start)) || charAt(text, start) == u'=' ||
           charAt(text, start) == u'>') // "==" and "=>"
        ++start;
    return start;
}

// The value after a ":", "=", "," or horizontal space that follows a secret name.
Range valueAfter(QStringView text, qsizetype separator)
{
    const bool isListItem{text[separator] == u','};
    const QStringView name{nameBeforeSeparator(text, separator)};
    if (!endsWithSecretName(name, text[separator] != u'='))
        return {};

    const qsizetype start{valueStartAfterSeparator(text, separator)};
    qsizetype quote{start};
    while (charAt(text, quote) == u'\\')
        ++quote;
    if (isQuote(charAt(text, quote)))
    {
        const qsizetype backslashes{quote - start};
        const qsizetype end{quotedValueEnd(text, quote + 1, text[quote], backslashes)};
        if (isListItem && charAt(text, end + backslashes + 1) == u':') // {"field": "password", "error": "empty"}
            return {};
        return {quote + 1, end};
    }
    if (isListItem)
        return {start, bracketValueEnd(text, start)};
    if (endsWithHeaderName(name))
        return {start, lineEnd(text, start)};
    const qsizetype end{plainValueEnd(text, start)};
    if (startsWithBracket(text, start))
        return {start, std::max(end, bracketValueEnd(text, start))};
    return {start, end};
}

// The word after an option, as in "--password value", unless that is an option too.
Range optionValue(QStringView text, qsizetype start)
{
    if (charAt(text, start + 1) != u'-' || !charAt(text, start + 2).isLetterOrNumber() ||
        isNamePart(charAt(text, start - 1)))
        return {};
    qsizetype nameEnd{start};
    while (isNamePart(charAt(text, nameEnd)))
        ++nameEnd;
    qsizetype value{nameEnd};
    while (isHorizontalSpace(charAt(text, value)))
        ++value;
    if (value == nameEnd || charAt(text, value) == u'-' || charAt(text, value) == u':')
        return {};
    return valueAfter(text, nameEnd);
}

// The text after the start of an XML element, as in <password>value</password>. A C++ name such as QList<Token> has no
// end, so it stays readable.
Range elementText(QStringView text, qsizetype startEnd)
{
    if (charAt(text, startEnd - 1) == u'/') // <password/>
        return {};
    qsizetype start{startEnd - 1};
    while (start >= 0 && text[start] != u'<' && text[start] != u'>')
        --start;
    if (charAt(text, start) != u'<')
        return {};
    qsizetype nameEnd{start + 1};
    while (isNamePart(text[nameEnd]) || text[nameEnd] == u':')
        ++nameEnd;
    if (!endsWithSecretName(text.sliced(start + 1, nameEnd - start - 1), false))
        return {};
    const qsizetype end{text.indexOf(u'<', startEnd)};
    if (end < 0)
        return {};
    if (text.sliced(end).startsWith(u"<![CDATA["))
    {
        const qsizetype sectionEnd{text.indexOf(u"]]>", end)};
        return {startEnd + 1, sectionEnd < 0 ? text.size() : sectionEnd + 3};
    }
    if (charAt(text, end + 1) != u'/')
        return {};
    return {startEnd + 1, end};
}

// A host list can contain bracketed addresses and empty ports. A port can have leading zeroes.
bool couldBeHosts(QStringView text)
{
    for (const QStringView host : text.tokenize(u','))
    {
        const qsizetype colon{host.indexOf(u':')};
        if (colon < 0 || host.startsWith(u'['))
            continue;
        QStringView port{host.sliced(colon + 1)};
        while (port.startsWith(u'0'))
            port = port.sliced(1);
        if (port.size() > 5 || !std::all_of(port.begin(), port.end(), [](QChar c) { return c.isDigit(); }))
            return false;
    }
    return true;
}

bool isSqlServerScheme(QStringView text)
{
    constexpr QStringView scheme{u"jdbc:sqlserver"};
    const qsizetype start{text.size() - scheme.size()};
    return start >= 0 && !isNamePart(charAt(text, start - 1)) &&
           text.sliced(start).compare(scheme, Qt::CaseInsensitive) == 0;
}

struct PropertyAssignment
{
    qsizetype secretSeparator{-1};
    bool ordinary{false};
};

// Bare query fields can contain @. A fresh query or fragment after @ can also follow a host with userinfo.
PropertyAssignment propertyAssignment(QStringView text, qsizetype start)
{
    PropertyAssignment assignment{-1, isNextName(text, start)};
    bool sawAtSign{false};
    for (qsizetype at{start}; at < text.size(); ++at)
    {
        const QChar c{text[at]};
        if (c.isSpace() || isSlash(c) || isQuote(c) || (sawAtSign && (c == u'?' || c == u'#')))
            break;
        if (c == u'@')
            sawAtSign = true;
        if (isSecretAssignment(text, at))
        {
            assignment.secretSeparator = at;
            break;
        }
        if (!assignment.ordinary && (c == u'&' || c == u';' || c == u',' || c == u'?' || c == u'#') &&
            isNextName(text, at + 1))
            assignment.ordinary = true;
    }
    return assignment;
}

qsizetype sqlServerWrapperEnd(QStringView text, qsizetype start)
{
    if (charAt(text, start) == u'{')
    {
        for (qsizetype at{start + 1}; at < text.size(); ++at)
        {
            if (text[at] != u'}')
                continue;
            if (charAt(text, at + 1) != u'}')
                return at + 1;
            ++at; // A doubled closing brace represents a literal brace in a JDBC property value.
        }
        return text.size();
    }

    qsizetype quote{start};
    while (charAt(text, quote) == u'\\')
        ++quote;
    if (!isQuote(charAt(text, quote)))
        return start;
    const qsizetype backslashes{quote - start};
    return std::min(quotedValueEnd(text, quote + 1, text[quote], backslashes) + backslashes + 1, text.size());
}

qsizetype sqlServerFieldEnd(QStringView text, qsizetype start)
{
    qsizetype end{start};
    while (end < text.size() && text[end] != u';' && !text[end].isSpace() && !isQuote(text[end]))
        ++end;
    return end;
}

// SQL Server uses semicolon-delimited properties. Scan the chain so an earlier secret cannot hide a later @.
Range sqlServerUserAfter(QStringView text, qsizetype firstProperty, Range user, bool hostList)
{
    qsizetype genericSecretEnd{0};
    qsizetype extendedSecretEnd{0};
    qsizetype atInField{-1};
    bool foundSecret{false};
    bool fieldHasAssignment{false};
    bool fieldIsSecret{false};
    qsizetype at{firstProperty + 1};
    for (; at < text.size(); ++at)
    {
        const QChar c{text[at]};
        if (c.isSpace() || isQuote(c))
            break;
        if (isSlash(c))
        {
            const qsizetype end{sqlServerFieldEnd(text, at)};
            // In a chain with a named secret, @host/path is ambiguous. Mask both the userinfo and property value.
            if (foundSecret && atInField >= 0 && atInField + 1 < at)
                return {user.start, end};
            if (fieldIsSecret && end > genericSecretEnd)
                return {user.start, end};
            break;
        }
        if (c == u'@')
        {
            atInField = at;
            if (!fieldIsSecret)
                user.end = at;
            continue;
        }
        if (c == u';')
        {
            if (fieldIsSecret && at > genericSecretEnd)
                extendedSecretEnd = at;
            fieldHasAssignment = false;
            fieldIsSecret = false;
            atInField = -1;
        }
        else if (c == u'=' && !fieldHasAssignment)
        {
            fieldHasAssignment = true;
            fieldIsSecret = isSecretAssignment(text, at);
            if (fieldIsSecret)
            {
                genericSecretEnd = valueAfter(text, at).end;
                foundSecret = true;
            }
            const qsizetype start{valueStartAfterSeparator(text, at)};
            const qsizetype end{sqlServerWrapperEnd(text, start)};
            if (end > start)
            {
                if (fieldIsSecret && text[start] == u'{' && end > genericSecretEnd)
                    extendedSecretEnd = end;
                at = end - 1;
                fieldIsSecret = false;
            }
        }
    }
    if (fieldIsSecret && at > genericSecretEnd)
        extendedSecretEnd = at;
    if (extendedSecretEnd > 0)
        return {user.start, std::max(user.end, extendedSecretEnd)};
    if (!hostList && foundSecret && user.isEmpty())
        return {user.start, firstProperty};
    return user;
}

// The part before "@" in "https://user:password@host".
Range userAfter(QStringView text, qsizetype start)
{
    Range user{start, start};
    qsizetype hostStart{start}; // as far as known, because a user and a password can contain "@" too
    for (qsizetype at{start}; at < text.size(); ++at)
    {
        const QChar c{text[at]};
        if (c.isSpace() || isSlash(c) || isQuote(c))
            break;
        if (c == u';' && isSqlServerScheme(text.left(start - 3)))
            return sqlServerUserAfter(text, at, user, couldBeHosts(text.sliced(hostStart, at - hostStart)));
        if (c == u'?' || c == u'#')
        {
            const QStringView hosts{text.sliced(hostStart, at - hostStart)};
            const bool hostList{couldBeHosts(hosts)};
            if (hostList && !hosts.endsWith(u':'))
                break;
            const PropertyAssignment assignment{propertyAssignment(text, at + 1)};
            // Let the named-value scanner mask the secret even if the authority could also be userinfo.
            if (assignment.secretSeparator >= 0)
            {
                if (!hostList)
                    return {start, at};
                break;
            }
            if (hostList && assignment.ordinary)
                break;
        }
        if (c == u'@')
        {
            user.end = at;
            hostStart = at + 1;
        }
    }
    return user;
}

Range secretAt(QStringView text, qsizetype at)
{
    switch (text[at].unicode())
    {
    case u':':
        if (startsUrl(text, at))
            return userAfter(text, at + 3);
        [[fallthrough]];
    case u'=':
        return isNameValueSeparator(text, at) ? valueAfter(text, at) : Range{};
    case u',': // Qt prints a map as ("name", value)("name", value)
        return isQuote(charAt(text, at - 1)) ? valueAfter(text, at) : Range{};
    case u'-':
        return optionValue(text, at);
    case u'>':
        return elementText(text, at);
    case u'b':
    case u'B':
    {
        constexpr QLatin1StringView bearer{"bearer"};
        if (isNamePart(charAt(text, at - 1)) || !text.sliced(at).startsWith(bearer, Qt::CaseInsensitive))
            return {};
        const qsizetype separator{at + bearer.size()};
        qsizetype start{separator};
        while (isHorizontalSpace(charAt(text, start)))
            ++start;
        if (start == separator)
            return {};
        if (charAt(text, start) == u'=' || charAt(text, start) == u':')
            return valueAfter(text, start);
        return valueAfter(text, separator);
    }
    default:
        return {};
    }
}

QString shortened(const QString& text, qsizetype maxLength)
{
    if (text.size() <= maxLength)
        return text;
    qsizetype start{maxLength / 2};
    qsizetype end{text.size() - (maxLength - start)};
    // Do not cut a character that needs two UTF-16 units.
    if (charAt(text, start - 1).isHighSurrogate())
        --start;
    if (charAt(text, end).isLowSurrogate())
        ++end;
    return text.left(start) + QString{" [... %1 characters left out ...] "}.arg(end - start) + text.sliced(end);
}

QJsonValue cleaned(const Redactor& redactor, const QJsonValue& value, qsizetype maxLength)
{
    if (value.isString())
        return redactor.text(value.toString(), maxLength);
    if (value.isObject())
        return redactor.fields(value.toObject(), maxLength);
    if (!value.isArray())
        return value;
    QJsonArray result;
    for (const QJsonValue& item : value.toArray())
        result.append(cleaned(redactor, item, maxLength));
    return result;
}

QString usableHome(const QString& folder)
{
    QString path{QDir::cleanPath(QDir::fromNativeSeparators(folder))};
    // The root of a drive or an unknown home would match nearly every path.
    if (!path.contains('/') || path.endsWith('/'))
        return {};
    if (path.startsWith("//")) // a network path, and one "/" already matches both
        path.remove(0, 1);
    return path;
}
} // namespace

Redactor::Redactor(const QStringList& homeFolders)
{
    for (const QString& folder : homeFolders)
    {
        const QString path{usableHome(folder)};
        if (path.isEmpty())
            continue;
        if (isSlash(path[0]))
            homes.append({path, {u'/', u'\\'}});
        else
            homes.append({path, {path[0].toLower(), path[0].toUpper()}});
    }
}

QString Redactor::text(const QString& original, qsizetype maxLength) const
{
    const QStringView text{original};
    QString result;
    qsizetype copied{0};
    for (qsizetype at{0}; at < text.size(); ++at)
    {
        // This runs for each character of each message, so only a character that can start something is looked at.
        const QChar c{text[at]};
        QLatin1StringView mark{hiddenHome};
        Range range;
        for (const Home& home : homes)
            if (range.isEmpty() && (c == home.starts[0] || c == home.starts[1]))
                range = homeAt(text, at, home.path);
        if (range.isEmpty())
        {
            mark = hiddenSecret;
            range = secretAt(text, at);
        }
        if (range.isEmpty())
            continue;
        result += text.sliced(copied, range.start - copied);
        result += mark;
        copied = range.end;
        at = range.end - 1;
    }
    if (copied == 0)
        return shortened(original, maxLength);
    result += text.sliced(copied);
    return shortened(result, maxLength);
}

QJsonObject Redactor::fields(const QJsonObject& original, qsizetype maxLength) const
{
    QJsonObject result;
    for (auto field{original.begin()}; field != original.end(); ++field)
    {
        QJsonValue value{hiddenSecret};
        if (!endsWithSecretName(field.key(), false))
            value = cleaned(*this, field.value(), maxLength);
        result.insert(text(field.key(), maxLength), value);
    }
    return result;
}

QStringList formsOfFolder(const QString& folder)
{
    std::error_code unknown;
    const std::filesystem::path target{std::filesystem::canonical(QFileInfo{folder}.filesystemFilePath(), unknown)};
    QStringList forms{folder, QFileInfo{target}.filePath()};
#ifdef Q_OS_WIN
    // %TEMP% has the short form when the user name is long or contains a dot.
    const QString path{QDir::toNativeSeparators(folder)};
    wchar_t shortPath[MAX_PATH]{};
    const DWORD length{GetShortPathNameW(reinterpret_cast<const wchar_t*>(path.utf16()), shortPath, MAX_PATH)};
    if (length < MAX_PATH) // else it does not fit
        forms.append(QDir::fromNativeSeparators(QString::fromWCharArray(shortPath, length)));
#endif
    forms.removeAll(QString{}); // for a folder that does not exist
    forms.removeDuplicates();
    return forms;
}
} // namespace smartflow::log
