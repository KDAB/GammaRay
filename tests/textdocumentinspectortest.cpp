/*
  textdocumentinspectortest.cpp

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "baseprobetest.h"
#include "testhelpers.h"

#include <plugins/textdocumentinspector/textdocumentmodel.h>

#include <common/objectbroker.h>

#include <QAbstractItemModelTester>
#include <QAbstractTextDocumentLayout>
#include <QItemSelectionModel>
#include <QSyntaxHighlighter>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

using namespace GammaRay;
using namespace TestHelpers;

class WorldHighlighter : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString &text) override
    {
        const auto start = text.indexOf(QLatin1String("World"));
        if (start >= 0)
            setFormat(start, 5, QColor(Qt::blue));
    }
};

class TextDocumentInspectorTest : public BaseProbeTest
{
    Q_OBJECT
private:
    QModelIndex find(QAbstractItemModel *model, const QString &text, int column = 0)
    {
        return searchFixedIndex(model, text, Qt::MatchRecursive, Qt::DisplayRole, column);
    }

    void selectDocument(QObject *object)
    {
        Probe::instance()->selectObject(object);
        QTest::qWait(1);
    }

    void deselectDocument()
    {
        ObjectBroker::selectionModel(m_documentsModel)->clearSelection();
    }

    QTextDocument *m_doc = nullptr;
    QTextTable *m_table = nullptr;
    QAbstractItemModel *m_documentsModel = nullptr;
    QAbstractItemModel *m_documentModel = nullptr;
    QAbstractItemModel *m_formatModel = nullptr;

private slots:
    void initTestCase()
    {
        createProbe();

        m_doc = new QTextDocument(this);
        m_doc->setObjectName(QStringLiteral("testDocument"));
        QTextCursor cursor(m_doc);
        cursor.insertText(QStringLiteral("Hello "));
        QTextCharFormat world;
        world.setFontWeight(QFont::Bold);
        world.setForeground(Qt::red);
        cursor.insertText(QStringLiteral("World"), world);

        m_table = cursor.insertTable(1, 2);
        cursor.insertText(QStringLiteral("A"));

        cursor.movePosition(QTextCursor::End);
        cursor.insertFrame(QTextFrameFormat());
        cursor.insertText(QStringLiteral("Framed"));

        cursor.movePosition(QTextCursor::End);
        QTextImageFormat image;
        image.setName(QStringLiteral("image.png"));
        cursor.insertImage(image);

        auto highlighter = new WorldHighlighter(m_doc);
        highlighter->rehighlight();
        QTest::qWait(1); // the probe registers new objects and creates the tool asynchronously

        m_documentsModel = ObjectBroker::model(QStringLiteral("com.kdab.GammaRay.TextDocumentsModel"));
        m_documentModel = ObjectBroker::model(QStringLiteral("com.kdab.GammaRay.TextDocumentModel"));
        m_formatModel = ObjectBroker::model(QStringLiteral("com.kdab.GammaRay.TextDocumentFormatModel"));
        QVERIFY(m_documentsModel);
        QVERIFY(m_documentModel);
        QVERIFY(m_formatModel);
    }

    void testDocumentsModel()
    {
        QAbstractItemModelTester tester(m_documentsModel);
        QVERIFY(find(m_documentsModel, QStringLiteral("testDocument")).isValid());
    }

    void testDocumentModel()
    {
        QAbstractItemModelTester tester(m_documentModel);
        QCOMPARE(m_documentModel->rowCount(), 0);

        selectDocument(m_doc);
        QCOMPARE(m_documentModel->rowCount(), 1);
        QCOMPARE(m_documentModel->index(0, 0).data().toString(), QStringLiteral("Root Frame"));
        QCOMPARE(m_documentModel->index(0, 1).data().toString(), QStringLiteral("Frame"));

        const auto block = find(m_documentModel, QStringLiteral("Block: Hello World"));
        QVERIFY(block.isValid());
        QCOMPARE(block.sibling(block.row(), 1).data().toString(), QStringLiteral("Block"));
        QVERIFY(!block.data(TextDocumentModel::BoundingBoxRole).toRectF().isEmpty());

        const auto fragment = find(m_documentModel, QStringLiteral("Fragment: World"));
        QVERIFY(fragment.isValid());
        QCOMPARE(fragment.sibling(fragment.row(), 1).data().toString(), QStringLiteral("Char"));
        const auto range = find(m_documentModel, QStringLiteral("Layout Range: World"));
        QVERIFY(range.isValid());
        QCOMPARE(range.parent(), fragment);

        const auto table = find(m_documentModel, QStringLiteral("Table"));
        QVERIFY(table.isValid());
        QCOMPARE(m_documentModel->rowCount(table), 2);
        const auto cell = find(m_documentModel, QStringLiteral("Cell 0x0"));
        QVERIFY(cell.isValid());
        QCOMPARE(cell.parent(), table);
        QCOMPARE(m_documentModel->index(0, 0, cell).data().toString(), QStringLiteral("Block: A"));
        QVERIFY(find(m_documentModel, QStringLiteral("Cell 0x1")).isValid());

        const auto frame = find(m_documentModel, QStringLiteral("Frame"));
        QVERIFY(frame.isValid());
        QCOMPARE(m_documentModel->index(0, 0, frame).data().toString(), QStringLiteral("Block: Framed"));

        QVERIFY(find(m_documentModel, QStringLiteral("Image: image.png"), 1).isValid());

        deselectDocument();
        QCOMPARE(m_documentModel->rowCount(), 0);
    }

    void testDocumentChange()
    {
        selectDocument(m_doc);
        QVERIFY(!find(m_documentModel, QStringLiteral("Fragment: Appended")).isValid());

        QTextCursor cursor(m_doc);
        cursor.movePosition(QTextCursor::End);
        cursor.insertBlock();
        cursor.insertText(QStringLiteral("Appended"));
        QVERIFY(find(m_documentModel, QStringLiteral("Fragment: Appended")).isValid());

        deselectDocument();
    }

    void testFormatModel()
    {
        QAbstractItemModelTester tester(m_formatModel);
        selectDocument(m_doc);

        const auto fragment = find(m_documentModel, QStringLiteral("Fragment: World"));
        QVERIFY(fragment.isValid());
        ObjectBroker::selectionModel(m_documentModel)
            ->select(fragment, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);

        QVERIFY(m_formatModel->rowCount() > 0);
        QCOMPARE(m_formatModel->columnCount(), 3);
        QCOMPARE(m_formatModel->headerData(0, Qt::Horizontal).toString(), QStringLiteral("Property"));
        QCOMPARE(m_formatModel->headerData(1, Qt::Horizontal).toString(), QStringLiteral("Value"));
        QCOMPARE(m_formatModel->headerData(2, Qt::Horizontal).toString(), QStringLiteral("Type"));

        const auto weight = find(m_formatModel, QStringLiteral("FontWeight"));
        QVERIFY(weight.isValid());
        QCOMPARE(weight.sibling(weight.row(), 1).data().toString(), QString::number(QFont::Bold));
        QCOMPARE(weight.sibling(weight.row(), 2).data().toString(), QStringLiteral("int"));

        const auto foreground = find(m_formatModel, QStringLiteral("ForegroundBrush"));
        QVERIFY(foreground.isValid());
        QVERIFY(foreground.sibling(foreground.row(), 1).data(Qt::DecorationRole).isValid());

        deselectDocument();
    }

    void testSelectDocumentParts()
    {
        selectDocument(m_table);
        QCOMPARE(m_documentModel->rowCount(), 1);
        deselectDocument();

        selectDocument(m_doc->documentLayout());
        QCOMPARE(m_documentModel->rowCount(), 1);
        deselectDocument();
    }
};

QTEST_MAIN(TextDocumentInspectorTest)

#include "textdocumentinspectortest.moc"
