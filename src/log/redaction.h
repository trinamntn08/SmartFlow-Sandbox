#pragma once
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <array>

namespace smartflow::log
{
/// @brief Prepares text for the log. Hides the home folder and common secrets, then shortens what is too long.
///
/// "~" replaces the home folder in each of its forms, such as C:/Users/ann.smith and the short form
/// C:/Users/ANNSMI~1.SMI. "***" replaces
/// - the user part of a web address, as in https://user:password@host,
/// - the word after "Bearer", and the rest of the line after "Authorization:" and "Cookie:",
/// - the value in name=value, name: value, "name": "value", --name value, <name>value</name> and ("name", value), when
///   the name ends in password, token, secret, api key or a similar word. Qt prints a map in the last form. A value
///   without quotes or brackets ends at a space or before the next name=value.
class Redactor
{
  public:
    // All forms of the home folder that a text can contain.
    explicit Redactor(const QStringList& homeFolders);

    // A text with more than maxLength characters keeps its start and its end.
    QString text(const QString& original, qsizetype maxLength) const;
    // The same for each name and text, at any depth. The value of a secret name is hidden whatever its type is.
    QJsonObject fields(const QJsonObject& original, qsizetype maxLength) const;

  private:
    struct Home
    {
        QString path;                // with "/" between folders
        std::array<QChar, 2> starts; // the characters that a text can have for the first one
    };

    QList<Home> homes;
};

// The folder, where it leads to when it is a link, and on Windows its short form, such as C:/Users/ANNSMI~1.SMI.
QStringList formsOfFolder(const QString& folder);
} // namespace smartflow::log
