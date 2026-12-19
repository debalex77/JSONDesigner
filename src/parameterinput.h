#pragma once
#include <QLocale>
#include <QObject>
#include <QVariant>

class QComboBox;
class QLabel;
class QPlainTextEdit;

class ParameterInput final : public QObject {
    Q_OBJECT
public:
    ParameterInput(QComboBox *type, QPlainTextEdit *editor, QLabel *warning, const QLocale &locale);
    void display(const QVariant &value, bool enabled = true);

signals:
    void valueChanged(const QVariant &value);

private:
    void readValue();
    QComboBox *m_type;
    QPlainTextEdit *m_editor;
    QLabel *m_warning;
    QLocale m_locale;
};
