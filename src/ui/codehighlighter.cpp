#include "codehighlighter.h"

#include <QColor>
#include <QStringList>

namespace {
QStringList keywordsFor(const QString &lang)
{
    if (lang == QLatin1String("cpp") || lang == QLatin1String("java") || lang == QLatin1String("csharp")
        || lang == QLatin1String("rust") || lang == QLatin1String("go") || lang == QLatin1String("javascript"))
        return QStringLiteral(
                   "auto bool break case catch char class const constexpr continue default delete do double else "
                   "enum explicit export extends extern false final float for fn func function if implements import "
                   "include inline int interface let long match mod mut namespace new nullptr null override package "
                   "private protected pub public return self short signed sizeof static struct super switch template "
                   "this throw true try type typedef typename union unsigned using var virtual void volatile while "
                   "async await yield def define pragma ifdef ifndef endif undef impl trait where string")
            .split(QLatin1Char(' '));
    if (lang == QLatin1String("python"))
        return QStringLiteral("and as assert async await break class continue def del elif else except False "
                              "finally for from global if import in is lambda None nonlocal not or pass raise "
                              "return True try while with yield self print")
            .split(QLatin1Char(' '));
    if (lang == QLatin1String("shell"))
        return QStringLiteral("if then else elif fi for while do done case esac function in return export local "
                              "echo set call goto exit")
            .split(QLatin1Char(' '));
    if (lang == QLatin1String("cmake"))
        return QStringLiteral("cmake_minimum_required project add_executable add_library target_link_libraries "
                              "target_include_directories find_package set if else elseif endif foreach endforeach "
                              "function endfunction option add_subdirectory enable_testing add_test install")
            .split(QLatin1Char(' '));
    if (lang == QLatin1String("sql"))
        return QStringLiteral("select from where insert into values update set delete create table index drop "
                              "alter join left right inner outer on and or not null primary key group by order "
                              "having limit as distinct SELECT FROM WHERE INSERT INTO VALUES UPDATE SET DELETE "
                              "CREATE TABLE INDEX DROP ALTER JOIN ON AND OR NOT NULL PRIMARY KEY GROUP BY ORDER")
            .split(QLatin1Char(' '));
    return {};
}
} // namespace

CodeHighlighter::CodeHighlighter(QTextDocument *document)
    : QSyntaxHighlighter(document)
{
    buildRules();
}

void CodeHighlighter::setLanguage(const QString &language)
{
    if (language == m_language)
        return;
    m_language = language;
    buildRules();
    rehighlight();
}

void CodeHighlighter::updateColors(bool dark)
{
    if (dark == m_dark && !m_rules.isEmpty())
        return;
    m_dark = dark;
    buildRules();
    rehighlight();
}

void CodeHighlighter::buildRules()
{
    m_rules.clear();
    m_blockStart = QRegularExpression();
    m_blockEnd = QRegularExpression();
    if (m_language == QLatin1String("plain"))
        return;

    auto fmt = [](const QColor &c, bool bold = false, bool italic = false) {
        QTextCharFormat f;
        f.setForeground(c);
        if (bold)
            f.setFontWeight(QFont::Bold);
        f.setFontItalic(italic);
        return f;
    };
    const QColor keyword = m_dark ? QColor(0x56, 0x9c, 0xd6) : QColor(0x00, 0x33, 0xb3);
    const QColor string = m_dark ? QColor(0xce, 0x91, 0x78) : QColor(0x06, 0x7d, 0x17);
    const QColor number = m_dark ? QColor(0xb5, 0xce, 0xa8) : QColor(0x17, 0x50, 0xeb);
    const QColor comment = m_dark ? QColor(0x6a, 0x99, 0x55) : QColor(0x8c, 0x8c, 0x8c);
    const QColor tag = m_dark ? QColor(0x4e, 0xc9, 0xb0) : QColor(0x87, 0x10, 0x94);
    m_commentFormat = fmt(comment, false, true);

    const QStringList keywords = keywordsFor(m_language);
    if (!keywords.isEmpty()) {
        const QString alternation = keywords.join(QLatin1Char('|'));
        m_rules.append({QRegularExpression(QStringLiteral("\\b(?:%1)\\b").arg(alternation)), fmt(keyword, true)});
    }
    m_rules.append({QRegularExpression(QStringLiteral("\\b(?:0x[0-9A-Fa-f]+|\\d+(?:\\.\\d+)?)\\b")), fmt(number)});

    if (m_language == QLatin1String("xml")) {
        m_rules.append({QRegularExpression(QStringLiteral("</?[A-Za-z_][\\w:.-]*|/?>")), fmt(tag, true)});
        m_rules.append({QRegularExpression(QStringLiteral("\\b[\\w:-]+(?==)")), fmt(keyword)});
    } else if (m_language == QLatin1String("markdown")) {
        m_rules.append({QRegularExpression(QStringLiteral("^#{1,6} .*")), fmt(keyword, true)});
        m_rules.append({QRegularExpression(QStringLiteral("`[^`]*`")), fmt(string)});
        m_rules.append({QRegularExpression(QStringLiteral("\\*\\*[^*]+\\*\\*")), fmt(tag, true)});
    } else if (m_language == QLatin1String("json") || m_language == QLatin1String("css")) {
        m_rules.append({QRegularExpression(QStringLiteral("\"[^\"]*\"\\s*(?=:)|[\\w-]+(?=\\s*:)")), fmt(keyword)});
    }
    if (m_language == QLatin1String("cpp"))
        m_rules.append({QRegularExpression(QStringLiteral("^\\s*#\\s*\\w+")), fmt(tag)});

    if (m_language != QLatin1String("markdown"))
        m_rules.append({QRegularExpression(QStringLiteral(R"("(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')")), fmt(string)});

    const bool hashComments = m_language == QLatin1String("python") || m_language == QLatin1String("shell")
        || m_language == QLatin1String("cmake");
    if (hashComments)
        m_rules.append({QRegularExpression(QStringLiteral("(?:^|\\s)#.*$")), m_commentFormat});
    else if (m_language == QLatin1String("sql"))
        m_rules.append({QRegularExpression(QStringLiteral("--.*$")), m_commentFormat});
    else if (m_language != QLatin1String("xml") && m_language != QLatin1String("markdown")
             && m_language != QLatin1String("json"))
        m_rules.append({QRegularExpression(QStringLiteral("//.*$")), m_commentFormat});

    if (m_language == QLatin1String("xml")) {
        m_blockStart = QRegularExpression(QStringLiteral("<!--"));
        m_blockEnd = QRegularExpression(QStringLiteral("-->"));
    } else if (!hashComments && m_language != QLatin1String("markdown") && m_language != QLatin1String("json")) {
        m_blockStart = QRegularExpression(QStringLiteral("/\\*"));
        m_blockEnd = QRegularExpression(QStringLiteral("\\*/"));
    }
}

void CodeHighlighter::highlightBlock(const QString &text)
{
    for (const Rule &rule : std::as_const(m_rules)) {
        auto it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            setFormat(int(m.capturedStart()), int(m.capturedLength()), rule.format);
        }
    }

    setCurrentBlockState(0);
    if (m_blockStart.pattern().isEmpty())
        return;
    int start = -1;
    int searchFrom = 0;
    if (previousBlockState() == 1) {
        start = 0; // inside a comment that began on an earlier line
    } else {
        const auto m = m_blockStart.match(text);
        if (m.hasMatch()) {
            start = int(m.capturedStart());
            searchFrom = int(m.capturedEnd());
        }
    }
    while (start >= 0) {
        const auto end = m_blockEnd.match(text, searchFrom);
        int length;
        if (!end.hasMatch()) {
            setCurrentBlockState(1);
            length = int(text.length()) - start;
        } else {
            length = int(end.capturedEnd()) - start;
        }
        setFormat(start, length, m_commentFormat);
        const auto next = m_blockStart.match(text, start + length);
        if (next.hasMatch()) {
            start = int(next.capturedStart());
            searchFrom = int(next.capturedEnd());
        } else {
            start = -1;
        }
    }
}
