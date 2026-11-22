#include "se2.h"

#include <math.h>
#include <stddef.h>

static const double pi = 3.14159265358979323846;

static bool point_is_finite(fl_point2 point)
{
    return isfinite(point.x_m) && isfinite(point.y_m);
}

bool fl_pose2_is_finite(fl_pose2 pose)
{
    return point_is_finite(pose.translation) && isfinite(pose.heading_rad);
}

fl_pose2 fl_se2_identity(void)
{
    return (fl_pose2){{0.0, 0.0}, 0.0};
}

bool fl_angle_wrap(double angle_rad, double *out)
{
    if (out == NULL || !isfinite(angle_rad)) {
        return false;
    }
    const double period = 2.0 * pi;
    double wrapped = fmod(angle_rad, period);
    if (wrapped >= pi) {
        wrapped -= period;
    } else if (wrapped < -pi) {
        wrapped += period;
    }
    *out = wrapped;
    return true;
}

static fl_point2 rotate(double angle_rad, fl_point2 point)
{
    const double cosine = cos(angle_rad);
    const double sine = sin(angle_rad);
    return (fl_point2){
        cosine * point.x_m - sine * point.y_m,
        sine * point.x_m + cosine * point.y_m
    };
}

bool fl_angle_distance(double first_rad, double second_rad, double *out)
{
    double first;
    double second;
    double difference;
    if (out == NULL || !fl_angle_wrap(first_rad, &first) ||
        !fl_angle_wrap(second_rad, &second) ||
        !fl_angle_wrap(first - second, &difference)) {
        return false;
    }
    *out = fabs(difference);
    return true;
}

bool fl_se2_apply(fl_pose2 transform, fl_point2 point, fl_point2 *out)
{
    double heading;
    if (out == NULL || !point_is_finite(transform.translation) ||
        !point_is_finite(point) || !fl_angle_wrap(transform.heading_rad, &heading)) {
        return false;
    }
    fl_point2 result = rotate(heading, point);
    result.x_m += transform.translation.x_m;
    result.y_m += transform.translation.y_m;
    if (!point_is_finite(result)) {
        return false;
    }
    *out = result;
    return true;
}

bool fl_se2_compose(fl_pose2 parent_mid, fl_pose2 mid_child, fl_pose2 *out)
{
    fl_pose2 result;
    double parent_heading;
    double child_heading;
    if (out == NULL ||
        !fl_angle_wrap(parent_mid.heading_rad, &parent_heading) ||
        !fl_angle_wrap(mid_child.heading_rad, &child_heading) ||
        !fl_se2_apply(parent_mid, mid_child.translation, &result.translation) ||
        !fl_angle_wrap(parent_heading + child_heading, &result.heading_rad)) {
        return false;
    }
    *out = result;
    return true;
}

bool fl_se2_inverse(fl_pose2 transform, fl_pose2 *out)
{
    fl_pose2 result;
    if (out == NULL || !point_is_finite(transform.translation) ||
        !fl_angle_wrap(-transform.heading_rad, &result.heading_rad)) {
        return false;
    }
    const fl_point2 negative = {-transform.translation.x_m, -transform.translation.y_m};
    result.translation = rotate(result.heading_rad, negative);
    if (!point_is_finite(result.translation)) {
        return false;
    }
    *out = result;
    return true;
}
