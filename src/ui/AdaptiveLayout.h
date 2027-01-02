#pragma once

#include <QByteArray>
#include <QWidget>

class QShortcut;
class QSplitter;
class QTableView;

// Lista de pistas y editor. Si hay ancho suficiente van lado a lado; si las
// columnas no caben, la lista ocupa toda la ventana y el editor es un panel
// lateral que se abre al pulsar una pista y se puede cerrar.
class AdaptiveLayout : public QWidget {
    Q_OBJECT
public:
    AdaptiveLayout(QWidget *listPane, QTableView *table, QWidget *editor, QWidget *parent = nullptr);

    bool isCompact() const { return m_compact; }
    bool isPanelOpen() const;
    void openPanel(); // sin efecto si el editor esta al lado de la lista
    void closePanel();
    void updateMode(); // la lista cambio de vista (tabla o dos lineas)

    // Proporciones de las dos columnas (tambien mientras se muestra compacto).
    QByteArray splitterState() const;

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    int sideBySideWidth() const;
    void setCompact(bool compact);
    void placePanel();

    QTableView *m_table = nullptr;
    QWidget *m_editor = nullptr;
    QSplitter *m_splitter = nullptr;
    QWidget *m_panel = nullptr;
    QWidget *m_header = nullptr;
    QWidget *m_scroll = nullptr;
    QShortcut *m_escape = nullptr;
    QByteArray m_wideState;
    bool m_compact = false;
};
