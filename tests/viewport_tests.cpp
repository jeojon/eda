#include <iostream>
#include <cmath>

#include "ViewportTransform.hpp"

bool NearlyEqual(double a, double b)
{
    return std::abs(a - b) < 1e-9;
}

int main()
{
    ViewportTransform viewport;

    viewport.SetCanvasSize(800, 600);

    // 测试 1：原点
    Point2D origin{0, 0};

    Point2D screenOrigin = viewport.ModelToScreen(origin);

    if (!NearlyEqual(screenOrigin.x, 400) ||
        !NearlyEqual(screenOrigin.y, 300))
    {
        std::cout << "Origin test failed\n";
        return 1;
    }

    // 测试 2：普通坐标转换
    Point2D modelPoint{2, 3};

    Point2D screenPoint =
        viewport.ModelToScreen(modelPoint);

    if (!NearlyEqual(screenPoint.x, 440) ||
        !NearlyEqual(screenPoint.y, 240))
    {
        std::cout << "ModelToScreen test failed\n";
        return 1;
    }

    // 测试 3：逆向转换
    Point2D restored =
        viewport.ScreenToModel(screenPoint);

    if (!NearlyEqual(restored.x, 2) ||
        !NearlyEqual(restored.y, 3))
    {
        std::cout << "ScreenToModel test failed\n";
        return 1;
    }

    std::cout << "All tests passed!\n";

    return 0;
}