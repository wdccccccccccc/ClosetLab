#pragma once
#include <QString>
class QWidget;

class CityPicker {
public:
    static bool choose(QWidget* parent, QString& label, double& lat, double& lon);
};
