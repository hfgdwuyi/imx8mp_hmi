#pragma once
class QPainter;
class QString;
class QImage;
class AppState;

void drawScan(QPainter& qp, const QString& family, const QImage& phantom, AppState& app);
void drawWorklist(QPainter& qp, const QString& family, AppState& app);
void drawService(QPainter& qp, const QString& family, AppState& app);
void drawLoadware(QPainter& qp, const QString& family, AppState& app);
