#include "textpreview.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QStringDecoder>

namespace fm::preview {

bool looksLikeText(const QByteArray &sample)
{
    if (sample.isEmpty())
        return true;
    if (const auto enc = QStringConverter::encodingForData(sample)) {
        if (*enc != QStringConverter::Utf8)
            return true; // UTF-16/32 BOM
    }
    if (sample.contains('\0'))
        return false;
    QStringDecoder utf8(QStringDecoder::Utf8);
    // Allow a broken multi-byte sequence at the very end (sample cut short).
    const QString decoded = utf8.decode(sample.left(qMax<qsizetype>(0, sample.size() - 3)));
    Q_UNUSED(decoded);
    if (!utf8.hasError())
        return true;
    int control = 0;
    for (char c : sample) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 && c != '\n' && c != '\r' && c != '\t' && c != '\f')
            ++control;
    }
    return control * 100 < sample.size() * 2; // < 2 % control bytes: legacy 8-bit text
}

QString languageForFile(const QString &fileName)
{
    static const QHash<QString, QString> byExt = {
        {QStringLiteral("c"), QStringLiteral("cpp")},      {QStringLiteral("h"), QStringLiteral("cpp")},
        {QStringLiteral("cpp"), QStringLiteral("cpp")},    {QStringLiteral("cc"), QStringLiteral("cpp")},
        {QStringLiteral("cxx"), QStringLiteral("cpp")},    {QStringLiteral("hpp"), QStringLiteral("cpp")},
        {QStringLiteral("hh"), QStringLiteral("cpp")},     {QStringLiteral("hxx"), QStringLiteral("cpp")},
        {QStringLiteral("ino"), QStringLiteral("cpp")},    {QStringLiteral("java"), QStringLiteral("java")},
        {QStringLiteral("kt"), QStringLiteral("java")},    {QStringLiteral("cs"), QStringLiteral("csharp")},
        {QStringLiteral("rs"), QStringLiteral("rust")},    {QStringLiteral("go"), QStringLiteral("go")},
        {QStringLiteral("py"), QStringLiteral("python")},  {QStringLiteral("pyw"), QStringLiteral("python")},
        {QStringLiteral("js"), QStringLiteral("javascript")}, {QStringLiteral("mjs"), QStringLiteral("javascript")},
        {QStringLiteral("ts"), QStringLiteral("javascript")}, {QStringLiteral("jsx"), QStringLiteral("javascript")},
        {QStringLiteral("tsx"), QStringLiteral("javascript")}, {QStringLiteral("qml"), QStringLiteral("javascript")},
        {QStringLiteral("json"), QStringLiteral("json")},  {QStringLiteral("sh"), QStringLiteral("shell")},
        {QStringLiteral("bash"), QStringLiteral("shell")}, {QStringLiteral("zsh"), QStringLiteral("shell")},
        {QStringLiteral("ps1"), QStringLiteral("shell")},  {QStringLiteral("bat"), QStringLiteral("shell")},
        {QStringLiteral("cmd"), QStringLiteral("shell")},  {QStringLiteral("cmake"), QStringLiteral("cmake")},
        {QStringLiteral("md"), QStringLiteral("markdown")}, {QStringLiteral("markdown"), QStringLiteral("markdown")},
        {QStringLiteral("xml"), QStringLiteral("xml")},    {QStringLiteral("html"), QStringLiteral("xml")},
        {QStringLiteral("htm"), QStringLiteral("xml")},    {QStringLiteral("ui"), QStringLiteral("xml")},
        {QStringLiteral("svg"), QStringLiteral("xml")},    {QStringLiteral("qrc"), QStringLiteral("xml")},
        {QStringLiteral("css"), QStringLiteral("css")},    {QStringLiteral("qss"), QStringLiteral("css")},
        {QStringLiteral("sql"), QStringLiteral("sql")},    {QStringLiteral("yml"), QStringLiteral("shell")},
        {QStringLiteral("yaml"), QStringLiteral("shell")}, {QStringLiteral("toml"), QStringLiteral("shell")},
        {QStringLiteral("ini"), QStringLiteral("shell")},
    };
    const QFileInfo fi(fileName);
    if (fi.fileName().compare(QLatin1String("CMakeLists.txt"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("cmake");
    if (fi.fileName() == QLatin1String("Makefile") || fi.fileName() == QLatin1String("Dockerfile"))
        return QStringLiteral("shell");
    return byExt.value(fi.suffix().toLower(), QStringLiteral("plain"));
}

TextPreview loadText(const QString &path, qint64 maxBytes)
{
    TextPreview result;
    QFile file(path);
    result.size = QFileInfo(path).size();
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = file.errorString();
        return result;
    }
    QByteArray data = file.read(maxBytes);
    if (data.isEmpty() && result.size > 0) {
        result.error = file.errorString();
        return result;
    }
    if (!looksLikeText(data.left(8192))) {
        result.kind = Kind::Binary;
        return result;
    }
    result.kind = Kind::Text;
    result.truncated = result.size > data.size();
    if (result.truncated) {
        const qsizetype nl = data.lastIndexOf('\n');
        if (nl > 0)
            data.truncate(nl + 1);
    }
    const auto enc = QStringConverter::encodingForData(data);
    QStringDecoder decoder(enc.value_or(QStringConverter::Utf8));
    result.text = decoder.decode(data);
    if (decoder.hasError())
        result.text = QString::fromLatin1(data);
    if (!result.text.isEmpty() && result.text.at(0) == QChar(0xFEFF))
        result.text.remove(0, 1);
    result.language = languageForFile(path);
    return result;
}

} // namespace fm::preview
