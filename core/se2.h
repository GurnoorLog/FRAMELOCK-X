#ifndef FRAMELOCK_SE2_H
#define FRAMELOCK_SE2_H

#include <stdbool.h>

typedef struct {
    double x_m;
    double y_m;
} fl_point2;

/* T_parent_child maps child coordinates to parent coordinates.
 * Translation is in meters and positive rotation is counterclockwise. */
typedef struct {
    fl_point2 translation;
    double heading_rad;
} fl_pose2;

bool fl_pose2_is_finite(fl_pose2 pose);
fl_pose2 fl_se2_identity(void);

/* Checked operations return false for null outputs or nonfinite inputs or
 * results. They write the output only on success. Angles are in [-pi, pi). */
bool fl_angle_wrap(double angle_rad, double *out);
bool fl_angle_distance(double first_rad, double second_rad, double *out);
bool fl_se2_apply(fl_pose2 transform, fl_point2 point, fl_point2 *out);
bool fl_se2_compose(fl_pose2 parent_mid, fl_pose2 mid_child, fl_pose2 *out);
bool fl_se2_inverse(fl_pose2 transform, fl_pose2 *out);

#endif
