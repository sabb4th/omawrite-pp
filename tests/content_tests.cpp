#include "contentblocks.h"
#include "documentexport.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QtTest>
#include <zip.h>

class ContentTests : public QObject {
    Q_OBJECT

    QTemporaryDir directory;
    QString owner;

    QString name(const QString &path) const { return directory.filePath(path); }
    bool put(const QString &path, const QByteArray &bytes) {
        const auto fullName = name(path);
        if (!QDir().mkpath(QFileInfo(fullName).absolutePath())) return false;
        QFile file(fullName);
        return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
    }
    QByteArray get(const QString &path) const {
        QFile file(name(path));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
    }
    static QByteArray entry(const QString &path, const char *part) {
        std::unique_ptr<zip_t, decltype(&zip_discard)> archive(
            zip_open(QFile::encodeName(path).constData(), ZIP_RDONLY, nullptr), zip_discard);
        if (!archive) return {};
        std::unique_ptr<zip_file_t, decltype(&zip_fclose)> file(
            zip_fopen(archive.get(), part, 0), zip_fclose);
        if (!file) return {};
        QByteArray data(1024 * 1024, Qt::Uninitialized);
        const auto n = zip_fread(file.get(), data.data(), data.size());
        return n <= 0 ? QByteArray{} : data.left(n);
    }

private slots:
    void initTestCase() {
        QVERIFY(directory.isValid());
        QVERIFY(put("notes/root.md", "Original"));
        owner = name("notes/root.md");
    }

    void resolvesExactNamesAndNestedSources() {
        QVERIFY(put("notes/a/note.md", "A"));
        QVERIFY(put("notes/b/note.md", "B\n/child.md"));
        QVERIFY(put("notes/b/child.md", "Child"));
        const auto b = name("notes/b/note.md");
        QCOMPARE(ContentBlocks::referenceFor(owner, b), QStringLiteral("/b/note.md"));
        ContentBlocks processor;
        const auto first = processor.expand("/a/note.md\n/b/note.md", owner);
        QCOMPARE(first.text, QStringLiteral("A\nB\nChild"));
        QVERIFY(first.files.contains(b));
        QVERIFY(first.files.contains(name("notes/b/child.md")));
        QVERIFY(put("notes/b/child.md", "Changed"));
        QCOMPARE(processor.expand("/b/note.md", owner).text, QStringLiteral("B\nChanged"));
    }

    void mapsUtf16AndPreservesSurroundingLines() {
        QVERIFY(put("notes/long.md", QByteArray(30, 'x')));
        QVERIFY(put("notes/s.md", "☕"));
        const QString source = "🙂 words\n/long.md\n/s.md\nafter";
        const auto page = ContentBlocks{}.expand(source, owner);
        const int first = source.indexOf('/');
        const int second = source.indexOf("/s.md");
        const int next = page.text.indexOf(QStringLiteral("☕"));
        QCOMPARE(page.sourceOffset(first - 1), first - 1);
        QCOMPARE(page.sourceOffset(first + 25), first);
        QCOMPARE(page.sourceOffset(next), second);
        QCOMPARE(page.sourceOffset(next + 2), int(source.indexOf("after")));
        QCOMPARE(page.sourceOffset(page.text.size()), int(source.size()));
    }

    void rejectsEscapesAndLoops() {
        QVERIFY(put("outside.md", "Never read me"));
        QVERIFY(QFile::link(name("outside.md"), name("notes/out.md")));
        QVERIFY(put("notes/recurse.md", "/root.md\nstill here"));
        const auto page = ContentBlocks{}.expand("/../outside.md\n/out.md\n/recurse.md\nend", owner);
        QVERIFY(!page.text.contains("Never read me"));
        QVERIFY(page.text.contains("Circular inclusion"));
        QVERIFY(page.text.endsWith("still here\nend"));
        QVERIFY(ContentBlocks::referenceFor(owner, name("outside.md")).isEmpty());
        QVERIFY(ContentBlocks::referenceFor(owner, owner).isEmpty());
        const auto absent = ContentBlocks{}.expand("/missing.md", owner);
        QVERIFY(absent.files.contains(name("notes/missing.md")));
        QVERIFY(ContentBlocks{}.expand("/recurse.md", {}).files.isEmpty());
    }

    void skipsFencedAndIndentedCode() {
        const QString literal = "```md\n/note.md\n```\n\n    /note.md\n/note.md is a sentence";
        const auto page = ContentBlocks{}.expand(literal, owner);
        QCOMPARE(page.text, literal);
        QVERIFY(page.files.isEmpty());
        QVERIFY(put("notes/fragment.js", "```\nhello"));
        QCOMPARE(ContentBlocks{}.expand("/fragment.js", owner).text, QStringLiteral("````javascript\n```\nhello\n````"));
    }

    void csvDialectsAndQuoting() {
        for (const auto sep : QStringLiteral(",;:\t ")) {
            const auto csv = QStringLiteral("Name%1Message\r\nAna%1\"A|B\"\rBob%1\"a \"\"quote\"\"\nand more\"\n").arg(sep);
            QVERIFY(put("notes/names.csv", csv.toUtf8()));
            const auto table = ContentBlocks{}.expand("/names.csv", owner).text;
            QCOMPARE(table, QStringLiteral("| Name | Message |\n| --- | --- |\n"
                                           "| Ana | A\\|B |\n| Bob | a \"quote\" and more |"));
        }
        QVERIFY(put("notes/single.csv", "Name,Message\n"));
        QVERIFY(ContentBlocks{}.expand("/single.csv", owner).text.contains("at least two rows"));
    }

    void localImages() {
        QVERIFY(put("notes/sub/images.md", "/a b.png\n![alt](<a b.png>)"));
        QImage image(2, 3, QImage::Format_RGB32);
        image.fill(Qt::black);
        QVERIFY(image.save(name("notes/sub/a b.png")));
        const QString source = "/sub/images.md";
        const auto page = ContentBlocks{}.expand(source, owner);
        QCOMPARE(page.text.count("(sub/a%20b.png)"), 2);
        const auto origin = QUrl::fromLocalFile(owner);
        QVERIFY(DocumentExport::html(source, origin).contains("data:image/png;base64,"));
        QVERIFY(DocumentExport::write(source, origin, "docx", name("image.docx")));
        QVERIFY(entry(name("image.docx"), "word/media/image2.png").startsWith("\x89PNG"));
    }

    void exportFormatsAndImport() {
        QVERIFY(put("notes/part.md", "A **word** & more.\n\n|A|B|\n|---|---|\n|x|y|"));
        const QString source = "# Title\n\n/part.md";
        const auto origin = QUrl::fromLocalFile(owner);
        for (const QString format : {"md", "html", "pdf", "docx", "odt"}) {
            const QString path = "copy." + format;
            QVERIFY2(DocumentExport::write(source, origin, format, name(path)), qPrintable(format));
            QVERIFY(!get(path).isEmpty());
        }
        QVERIFY(get("copy.md").contains("A **word** & more."));
        QVERIFY(get("copy.html").contains("<strong>word</strong>"));
        QVERIFY(get("copy.pdf").startsWith("%PDF"));
        QVERIFY(entry(name("copy.odt"), "content.xml").contains("Title"));
        const auto doc = entry(name("copy.docx"), "word/document.xml");
        QVERIFY(doc.contains("<w:tbl>"));
        QVERIFY(doc.contains("word"));
        QXmlStreamReader reader(doc);
        while (!reader.atEnd()) reader.readNext();
        QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
        const auto imported = DocumentExport::readDocx(name("copy.docx"));
        QVERIFY(imported.contains("Title"));
        QVERIFY(imported.contains("**word**"));
        QVERIFY(imported.contains("| x | y |"));
        QCOMPARE(get("notes/root.md"), QByteArray("Original"));
    }

    void preventsAccidentalOverwriteAndInvalidInput() {
        QVERIFY(put("notes/source.md", "Source"));
        QVERIFY(put("bad.docx", "not a zip"));
        const auto origin = QUrl::fromLocalFile(owner);
        QVERIFY(!DocumentExport::write("replace", origin, "md", owner));
        QVERIFY(!DocumentExport::write("/source.md", origin, "md", name("notes/source.md")));
        QVERIFY(!DocumentExport::write("X", origin, "pdf", name("notes/source.md")));
        QCOMPARE(get("notes/source.md"), QByteArray("Source"));
        QVERIFY(DocumentExport::readDocx(name("bad.docx")).isEmpty());
    }

    void clipboardUsesExpandedRevision() {
        QVERIFY(put("notes/copy.md", "**Hi**"));
        DocumentExport exporter;
        const auto origin = QUrl::fromLocalFile(owner);
        exporter.copy("/copy.md", origin, "md");
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("**Hi**"));
        exporter.copy("/copy.md", origin, "formatted");
        QVERIFY(QGuiApplication::clipboard()->mimeData()->hasHtml());
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Hi"));
    }
};

QTEST_MAIN(ContentTests)
#include "content_tests.moc"
