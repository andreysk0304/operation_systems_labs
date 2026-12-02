#include "contracts.h"

#include <math.h>

float Derivative(float A, float deltaX) {
    double x = A;
    double step = deltaX;
    return (cos(x + step) - cos(x - step)) / (2 * step);
}

float Square(float A, float B) {
    return 0.5 * A * B;
}
