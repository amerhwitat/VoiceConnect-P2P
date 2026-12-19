#include "smart_rnn.h"

#include <cstdlib>
#include <iostream>
#include <string>

int main() {
    vc::SmartRnn model;
    for (int event : {0, 1, 0, 1, 0, 1, 2, 1, 0}) model.observe(event);
    if (model.observations() != 9) return 1;
    const int prediction = model.predictNext();
    if (prediction < 0 || prediction >= vc::SmartRnn::kOutputs) return 2;

    const std::string snapshot = model.serialize();
    vc::SmartRnn restored;
    if (!restored.deserialize(snapshot)) return 3;
    if (restored.observations() != model.observations()) return 4;
    if (restored.predictNext() != prediction) return 5;

    vc::SmartRnn invalid;
    if (invalid.deserialize("1 99")) return 6;
    if (invalid.deserialize("1 0 nan")) return 7;
    std::cout << "SmartRnn serialization and bounded prediction passed\n";
    return 0;
}
