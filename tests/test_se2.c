#include "se2.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

static const double pi = 3.14159265358979323846;

static bool near(double actual, double expected)
{
    return fabs(actual - expected) <= 1e-12;
}

static bool at(fl_point2 point, double x, double y)
{
    return near(point.x_m, x) && near(point.y_m, y);
}

static bool identity(void)
{
    const fl_pose2 transform = {{0.0, 0.0}, 0.0};
    fl_point2 point = {-3.0, 9.0};
    CHECK(fl_pose2_is_finite(transform));
    CHECK(fl_se2_apply(transform, point, &point));
    CHECK(at(point, -3.0, 9.0));
    return true;
}

static bool translation(void)
{
    fl_point2 output;
    CHECK(fl_se2_apply((fl_pose2){{4.0, -2.0}, 0.0}, (fl_point2){1.0, 3.0}, &output));
    CHECK(at(output, 5.0, 1.0));
    return true;
}

static bool rotation(void)
{
    fl_point2 output;
    CHECK(fl_se2_apply((fl_pose2){{0.0, 0.0}, pi / 2.0}, (fl_point2){2.0, 1.0}, &output));
    CHECK(at(output, -1.0, 2.0));
    return true;
}

static bool composition(void)
{
    const fl_pose2 parent_mid = {{2.0, 3.0}, pi / 2.0};
    const fl_pose2 mid_child = {{1.0, 4.0}, pi / 2.0};
    const fl_point2 point = {5.0, -3.0};
    fl_pose2 composed;
    fl_point2 sequential;
    fl_point2 direct;
    CHECK(fl_se2_compose(parent_mid, mid_child, &composed));
    CHECK(at(composed.translation, -2.0, 4.0));
    CHECK(near(composed.heading_rad, -pi));
    CHECK(fl_se2_apply(mid_child, point, &sequential));
    CHECK(fl_se2_apply(parent_mid, sequential, &sequential));
    CHECK(fl_se2_apply(composed, point, &direct));
    CHECK(at(direct, sequential.x_m, sequential.y_m));
    CHECK(fl_se2_compose(mid_child, parent_mid, &composed));
    CHECK(at(composed.translation, -2.0, 6.0));
    return true;
}

static bool inverse(void)
{
    const fl_pose2 transform = {{1.7, -3.2}, 0.61};
    fl_pose2 inverted;
    fl_pose2 composed;
    fl_point2 point = {-3.1, 4.2};
    CHECK(fl_se2_inverse(transform, &inverted));
    CHECK(fl_se2_apply(transform, point, &point));
    CHECK(fl_se2_apply(inverted, point, &point));
    CHECK(at(point, -3.1, 4.2));
    CHECK(fl_se2_compose(transform, inverted, &composed));
    CHECK(at(composed.translation, 0.0, 0.0));
    CHECK(near(composed.heading_rad, 0.0));
    return true;
}

static bool angles(void)
{
    double wrapped;
    fl_pose2 composed;
    const fl_pose2 huge_angle = {{0.0, 0.0}, DBL_MAX};
    CHECK(fl_angle_wrap(pi, &wrapped) && near(wrapped, -pi));
    CHECK(fl_angle_wrap(-pi, &wrapped) && near(wrapped, -pi));
    CHECK(fl_angle_wrap(7.0 * pi / 2.0, &wrapped) && near(wrapped, -pi / 2.0));
    CHECK(fl_angle_wrap(-7.0 * pi / 2.0, &wrapped) && near(wrapped, pi / 2.0));
    CHECK(fl_angle_wrap(DBL_MAX, &wrapped) && wrapped >= -pi && wrapped < pi);
    CHECK(fl_se2_compose(huge_angle, huge_angle, &composed));
    CHECK(fl_angle_wrap(2.0 * wrapped, &wrapped) && near(composed.heading_rad, wrapped));
    return true;
}

static bool nonfinite(void)
{
    const double invalid[] = {NAN, INFINITY, -INFINITY};
    const fl_pose2 unit = {{0.0, 0.0}, 0.0};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        const double n = invalid[i];
        const fl_pose2 bad[] = {{{n, 0.0}, 0.0}, {{0.0, n}, 0.0}, {{0.0, 0.0}, n}};
        fl_point2 point = {4.0, 5.0};
        fl_pose2 pose = {{4.0, 5.0}, 0.5};
        double angle = 1.0;
        for (size_t j = 0; j < sizeof bad / sizeof bad[0]; ++j) {
            CHECK(!fl_pose2_is_finite(bad[j]));
            CHECK(!fl_se2_apply(bad[j], point, &point));
            CHECK(!fl_se2_compose(unit, bad[j], &pose));
            CHECK(!fl_se2_compose(bad[j], unit, &pose));
            CHECK(!fl_se2_inverse(bad[j], &pose));
        }
        CHECK(!fl_se2_apply(unit, (fl_point2){n, 0.0}, &point));
        CHECK(!fl_se2_apply(unit, (fl_point2){0.0, n}, &point));
        CHECK(!fl_angle_wrap(n, &angle));
        CHECK(at(point, 4.0, 5.0));
        CHECK(at(pose.translation, 4.0, 5.0) && pose.heading_rad == 0.5);
        CHECK(angle == 1.0);
    }
    return true;
}

static bool overflow(void)
{
    const fl_pose2 huge = {{DBL_MAX, 0.0}, 0.0};
    fl_point2 point = {4.0, 5.0};
    fl_pose2 pose = {{4.0, 5.0}, 0.5};
    CHECK(!fl_se2_apply(huge, huge.translation, &point));
    CHECK(!fl_se2_compose(huge, huge, &pose));
    CHECK(!fl_se2_inverse((fl_pose2){{DBL_MAX, DBL_MAX}, pi / 4.0}, &pose));
    CHECK(at(point, 4.0, 5.0));
    CHECK(at(pose.translation, 4.0, 5.0) && pose.heading_rad == 0.5);
    return true;
}

static bool null_output(void)
{
    const fl_pose2 unit = {{0.0, 0.0}, 0.0};
    CHECK(!fl_angle_wrap(0.0, NULL));
    CHECK(!fl_se2_apply(unit, unit.translation, NULL));
    CHECK(!fl_se2_compose(unit, unit, NULL));
    CHECK(!fl_se2_inverse(unit, NULL));
    return true;
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        bool (*run)(void);
    } cases[] = {
        {"identity", identity}, {"translation", translation}, {"rotation", rotation},
        {"composition", composition}, {"inverse", inverse}, {"angles", angles},
        {"nonfinite", nonfinite}, {"overflow", overflow}, {"null_output", null_output}
    };
    for (size_t i = 0; argc == 2 && i < sizeof cases / sizeof cases[0]; ++i) {
        if (strcmp(argv[1], cases[i].name) == 0) {
            return cases[i].run() ? 0 : 1;
        }
    }
    fprintf(stderr, "Supply a known SE(2) test case.\n");
    return 2;
}
