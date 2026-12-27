#include "codehighlighter.h"

#include <QCache>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLibrary>
#include <QSet>
#include <QStandardPaths>
#include <tree_sitter/api.h>

namespace {
struct Grammar {
    QLibrary library;
    TSParser *parser = nullptr;
    ~Grammar() { ts_parser_delete(parser); }
};

Grammar *load(const QString &name) {
    static const QHash<QString, QString> aliases{
        {"js","javascript"}, {"ts","typescript"}, {"py","python"}, {"sh","bash"},
        {"c++","cpp"}, {"rs","rust"}, {"yml","yaml"}, {"rb","ruby"}, {"shell","bash"}};
    static const QSet<QString> supported{
        "c","cpp","python","javascript","typescript","tsx","lua","go","ruby","bash",
        "rust","java","xml","html","json","css","yaml","toml","sql","kotlin","swift","php"};
    const QString lang = aliases.value(name, name);
    if (!supported.contains(lang))
        return nullptr;
    // Only known grammar names in installed plugin directories. A Markdown
    // info string cannot specify a library path.
    static thread_local QCache<QString, Grammar> grammars(6);
    if (auto *cached = grammars.object(lang))
        return cached;
    auto *g = new Grammar;
    const QString module = lang + ".so";
    const auto data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    for (const QString &path : {"/usr/lib/libtree-sitter-" + module, "/usr/lib/tree-sitter/" + module,
                                 "/usr/lib/nvim/parser/" + module, data + "/nvim/site/parser/" + module}) {
        if (!QFileInfo(path).isFile())
            continue;
        g->library.setFileName(path);
        using Factory = const TSLanguage *(*)();
        auto factory = reinterpret_cast<Factory>(g->library.resolve(("tree_sitter_" + lang).toLatin1()));
        if (factory) {
            g->parser = ts_parser_new();
            if (ts_parser_set_language(g->parser, factory()))
                break;
            ts_parser_delete(g->parser);
            g->parser = nullptr;
        }
        g->library.unload();
    }
    grammars.insert(lang, g);
    return g;
}

QString category(QByteArrayView name, bool named) {
    if (name.contains("comment")) return "comment";
    if (name == "string" || name == "string_literal" || name == "char_literal"
            || name == "template_string" || name == "string_content") return "string";
    if (name.contains("number") || name == "integer" || name == "float"
            || name == "true" || name == "false" || name == "null") return "literal";
    if (name == "type_identifier" || name == "primitive_type" || name == "tag_name"
            || name == "builtin_type" || name == "function_identifier") return "type";
    if (!named && !name.isEmpty() && name.front() >= 'a' && name.front() <= 'z')
        return "keyword";
    return {};
}
}

QString CodeHighlighter::render(const QString &code, const QString &language) {
    if (language.isEmpty() || code.size() > 128 * 1024)
        return code.toHtmlEscaped();
    auto *g = load(language.toLower());
    if (!g || !g->parser)
        return code.toHtmlEscaped();
    const QByteArray utf8 = code.toUtf8();
    auto *tree = ts_parser_parse_string(g->parser, nullptr, utf8.constData(), utf8.size());
    if (!tree)
        return code.toHtmlEscaped();

    QString html;
    int pos = 0;
    const auto append = [&](int end) {
        html += QString::fromUtf8(utf8.constData() + pos, end - pos).toHtmlEscaped();
        pos = end;
    };
    TSTreeCursor cursor = ts_tree_cursor_new(ts_tree_root_node(tree));
    for (;;) {
        const auto node = ts_tree_cursor_current_node(&cursor);
        const auto kind = category(ts_node_type(node), ts_node_is_named(node));
        if (kind.isEmpty() && ts_tree_cursor_goto_first_child(&cursor))
            continue;
        const int start = ts_node_start_byte(node), end = ts_node_end_byte(node);
        if (!kind.isEmpty() && start >= pos && end > start && end <= utf8.size()) {
            append(start);
            html += "<span class=\"tok-" + kind + "\">";
            append(end);
            html += "</span>";
        }
        while (!ts_tree_cursor_goto_next_sibling(&cursor)) {
            if (!ts_tree_cursor_goto_parent(&cursor)) {
                append(utf8.size());
                ts_tree_cursor_delete(&cursor);
                ts_tree_delete(tree);
                return html;
            }
        }
    }
}
