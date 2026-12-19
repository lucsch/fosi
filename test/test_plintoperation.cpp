#include <gtest/gtest.h>

#include <cmath>

#include "plintoperation.h"

namespace {

// Plane through 3 points, the layers are not needed to compute dip / direction.
class PlaneInfo : public ::testing::Test {
  protected:
    PlIntOperation m_op{nullptr, 0, nullptr};

    void AddPoint(double x, double y, double z) {
        OGRPoint pt(x, y, z);
        m_op.GetPointsRef()->addGeometry(&pt);
    }
};

const double kTan30 = std::tan(30.0 * M_PI / 180.0);

}  // namespace

TEST_F(PlaneInfo, NeedsThreePoints) {
    double dip = 0, direction = 0;
    EXPECT_FALSE(m_op.GetPlaneInfo(dip, direction));
    AddPoint(0, 0, 0);
    AddPoint(10, 0, 0);
    EXPECT_FALSE(m_op.GetPlaneInfo(dip, direction));
}

TEST_F(PlaneInfo, DipTowardEast) {
    // z decreases toward +x: dip 30° toward 90°
    AddPoint(0, 0, 0);
    AddPoint(10, 0, -10 * kTan30);
    AddPoint(0, 10, 0);
    double dip = 0, direction = 0;
    ASSERT_TRUE(m_op.GetPlaneInfo(dip, direction));
    EXPECT_NEAR(dip, 30.0, 1e-9);
    EXPECT_NEAR(direction, 90.0, 1e-9);
}

TEST_F(PlaneInfo, DipTowardSouthWhateverThePointOrder) {
    // z = y: dip 45° toward 180°, the result must not depend on the point order
    AddPoint(0, 10, 10);
    AddPoint(0, 0, 0);
    AddPoint(10, 0, 0);
    double dip = 0, direction = 0;
    ASSERT_TRUE(m_op.GetPlaneInfo(dip, direction));
    EXPECT_NEAR(dip, 45.0, 1e-9);
    EXPECT_NEAR(direction, 180.0, 1e-9);
}

TEST_F(PlaneInfo, RealPoints) {
    // points of the former CxxTest test, expected values computed independently
    // (dip = angle of the upward normal, direction = azimuth of its horizontal part)
    AddPoint(587494.64, 99399.84, 1242.15);
    AddPoint(587497.41, 99398.54, 1240.59);
    AddPoint(587502.90, 99391.81, 1238.57);
    double dip = 0, direction = 0;
    ASSERT_TRUE(m_op.GetPlaneInfo(dip, direction));
    EXPECT_NEAR(dip, 36.1791, 1e-3);
    EXPECT_NEAR(direction, 69.3375, 1e-3);
}

TEST_F(PlaneInfo, HorizontalPlaneHasNoDip) {
    AddPoint(0, 0, 500);
    AddPoint(10, 0, 500);
    AddPoint(0, 10, 500);
    double dip = -1, direction = -1;
    ASSERT_TRUE(m_op.GetPlaneInfo(dip, direction));
    EXPECT_DOUBLE_EQ(dip, 0.0);
    EXPECT_DOUBLE_EQ(direction, 0.0);
}

TEST_F(PlaneInfo, CollinearPointsAreRejected) {
    AddPoint(0, 0, 0);
    AddPoint(10, 10, 10);
    AddPoint(20, 20, 20);
    double dip = 0, direction = 0;
    EXPECT_FALSE(m_op.GetPlaneInfo(dip, direction));
    EXPECT_FALSE(std::isnan(dip));
    EXPECT_FALSE(std::isnan(direction));
}

TEST_F(PlaneInfo, ClearPoints) {
    double dip = 0, direction = 0;
    EXPECT_FALSE(m_op.ClearPoints());
    AddPoint(0, 0, 0);
    AddPoint(10, 0, -10 * kTan30);
    AddPoint(0, 10, 0);
    EXPECT_TRUE(m_op.ClearPoints());
    EXPECT_FALSE(m_op.GetPlaneInfo(dip, direction));
}
