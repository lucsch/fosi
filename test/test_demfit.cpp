#include <gdal_priv.h>
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

#include "core/demutil.h"

namespace {

const int kSize = 5;

// DEM in memory (GDAL MEM driver)
class MemDem {
  public:
    explicit MemDem(const std::vector<float>& values, int width = kSize, int height = kSize)
        : m_width(width), m_height(height) {
        GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("MEM");
        m_ds = driver->Create("", width, height, 1, GDT_Float32, nullptr);
        if (!values.empty()) {
            CPLErr err = Band()->RasterIO(GF_Write, 0, 0, width, height, const_cast<float*>(values.data()), width,
                                          height, GDT_Float32, 0, 0);
            EXPECT_EQ(err, CE_None);
        }
    }
    ~MemDem() {
        GDALClose(m_ds);
    }
    MemDem(const MemDem&) = delete;
    MemDem& operator=(const MemDem&) = delete;

    GDALRasterBand* Band() {
        return m_ds->GetRasterBand(1);
    }
    std::vector<float> Values() {
        std::vector<float> values(static_cast<size_t>(m_width) * m_height);
        EXPECT_EQ(Band()->RasterIO(GF_Read, 0, 0, m_width, m_height, values.data(), m_width, m_height, GDT_Float32,
                                   0, 0),
                  CE_None);
        return values;
    }

  private:
    GDALDataset* m_ds = nullptr;
    int m_width;
    int m_height;
};

std::vector<float> FlatDem(float z, int size = kSize) {
    return std::vector<float>(size * size, z);
}

const int kCenter = 2 * kSize + 2;

// SLBL of the surface used by ResultOfAKnownSurface, computed with the sequential implementation
// (before the buffer swap and OpenMP)
const int kReferenceIterations = 55;
const double kReferenceVolume = 1786.588752746582;

}  // namespace

TEST(DemFitSLBL, FlatDemIsUnchanged) {
    MemDem input(FlatDem(100.f));
    MemDem output({});
    ParFit param;
    demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);

    EXPECT_EQ(output.Values(), FlatDem(100.f));
    EXPECT_DOUBLE_EQ(param.volume, 0.0);
}

TEST(DemFitSLBL, PeakIsRemoved) {
    std::vector<float> dem = FlatDem(100.f);
    dem[kCenter] = 110.f;
    MemDem input(dem);
    MemDem output({});
    ParFit param;
    demFit(SLBL, output.Band(), input.Band(), nullptr, 2.0, -2.0, param);

    EXPECT_EQ(output.Values(), FlatDem(100.f));
    // 10 m removed on one pixel of 2 x 2 m
    EXPECT_DOUBLE_EQ(param.volume, 40.0);
}

TEST(DemFitSLBL, NeverRaisesTheSurface) {
    // a pit isn't filled, it lowers its neighbours: the SLBL surface stays at or below
    // the topography everywhere, the borders are fixed
    std::vector<float> dem = FlatDem(100.f);
    dem[kCenter] = 90.f;
    MemDem input(dem);
    MemDem output({});
    ParFit param;
    demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);

    std::vector<float> result = output.Values();
    for (size_t i = 0; i < result.size(); i++) {
        EXPECT_LE(result[i], dem[i]) << "pixel " << i;
    }
    EXPECT_FLOAT_EQ(result[kCenter], 90.f);
    EXPECT_FLOAT_EQ(result[0], 100.f);
    EXPECT_GT(param.volume, 0.0);
}

TEST(DemFitSLBL, MaxThicknessLimitsTheDepth) {
    std::vector<float> dem = FlatDem(100.f);
    dem[kCenter] = 110.f;
    MemDem input(dem);
    MemDem output({});
    ParFit param;
    param.maxThickness = 4.0;
    demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);

    EXPECT_FLOAT_EQ(output.Values()[kCenter], 106.f);
}

// --- NoData (bug 2) ---

TEST(DemFitSLBL, NoDataBorderDoesNotPullTheSurfaceDown) {
    // left column without data: before the fix the pixels next to it were lowered toward -9999
    const int size = 7;
    std::vector<float> dem = FlatDem(100.f, size);
    for (int row = 0; row < size; row++) {
        dem[row * size] = -9999.f;
    }
    MemDem input(dem, size, size);
    input.Band()->SetNoDataValue(-9999.0);
    MemDem output({}, size, size);
    ParFit param;
    demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);

    EXPECT_EQ(output.Values(), dem);
    EXPECT_DOUBLE_EQ(param.volume, 0.0);
    int has_nodata = FALSE;
    EXPECT_DOUBLE_EQ(output.Band()->GetNoDataValue(&has_nodata), -9999.0);
    EXPECT_TRUE(has_nodata);
}

TEST(DemFitSLBL, PeakIsRemovedNextToNoData) {
    const int size = 7;
    std::vector<float> dem = FlatDem(100.f, size);
    dem[1 * size + 1] = -9999.f;
    dem[4 * size + 4] = 110.f;
    MemDem input(dem, size, size);
    input.Band()->SetNoDataValue(-9999.0);
    MemDem output({}, size, size);
    ParFit param;
    demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);

    std::vector<float> expected = FlatDem(100.f, size);
    expected[1 * size + 1] = -9999.f;
    EXPECT_EQ(output.Values(), expected);
    EXPECT_DOUBLE_EQ(param.volume, 10.0);
}

TEST(DemFitSLBL, NaNNoDataDoesNotSpread) {
    const int size = 7;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    std::vector<float> dem = FlatDem(100.f, size);
    dem[2 * size + 2] = nan;
    dem[4 * size + 4] = 110.f;
    MemDem input(dem, size, size);
    input.Band()->SetNoDataValue(std::numeric_limits<double>::quiet_NaN());
    MemDem output({}, size, size);
    ParFit param;
    demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);

    std::vector<float> result = output.Values();
    for (int i = 0; i < size * size; i++) {
        if (i == 2 * size + 2) {
            EXPECT_TRUE(std::isnan(result[i]));
        } else {
            EXPECT_FLOAT_EQ(result[i], 100.f) << "pixel " << i;
        }
    }
    EXPECT_DOUBLE_EQ(param.volume, 10.0);
}

// --- Cancellation (bug 4) ---

TEST(DemFitSLBL, CancelLeavesTheOutputUntouched) {
    std::vector<float> dem = FlatDem(100.f);
    dem[kCenter] = 110.f;
    MemDem input(dem);
    MemDem output(FlatDem(-1.f));
    ParFit param;
    param.reportInterval = 1;
    param.reportProgress = [](const char*, void*) { return false; };  // cancel at the first report
    int ret = demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);

    EXPECT_EQ(ret, DEMFIT_CANCELLED);
    EXPECT_EQ(output.Values(), FlatDem(-1.f));
}

// --- Same result whatever the number of threads ---

TEST(DemFitSLBL, ResultOfAKnownSurface) {
    const int size = 40;
    std::vector<float> dem(size * size);
    for (int row = 0; row < size; row++) {
        for (int col = 0; col < size; col++) {
            dem[row * size + col] = static_cast<float>(100.0 + 10.0 * std::sin(col / 5.0) * std::cos(row / 7.0));
        }
    }
    MemDem input(dem, size, size);
    MemDem output({}, size, size);
    ParFit param;
    int iterations = demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);

    EXPECT_EQ(iterations, kReferenceIterations);
    EXPECT_NEAR(param.volume, kReferenceVolume, 1e-6 * kReferenceVolume);
}

// --- Benchmark, disabled by default ---
// FosiTests --gtest_also_run_disabled_tests --gtest_filter='*Benchmark*'
// Size with FOSI_BENCH_SIZE (default 1000), threads with OMP_NUM_THREADS.
TEST(DemFitSLBL, DISABLED_Benchmark) {
    const char* env = std::getenv("FOSI_BENCH_SIZE");
    const int size = env ? std::atoi(env) : 1000;
    std::vector<float> dem(static_cast<size_t>(size) * size);
    for (int row = 0; row < size; row++) {
        for (int col = 0; col < size; col++) {
            dem[static_cast<size_t>(row) * size + col] =
                static_cast<float>(1000.0 + 0.2 * row + 40.0 * std::sin(col / 37.0) * std::cos(row / 53.0) +
                                   5.0 * std::sin(col * 1.7 + row * 0.3));
        }
    }
    MemDem input(dem, size, size);
    MemDem output({}, size, size);
    ParFit param;
    param.maxiter = 300;
    param.mindiff = 0.0;  // never converges: always maxiter iterations

    auto start = std::chrono::steady_clock::now();
    int iterations = demFit(SLBL, output.Band(), input.Band(), nullptr, 1.0, -1.0, param);
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    std::printf("SLBL %dx%d: %d iterations in %.3f s (%.2f ms/iteration), volume %.10g\n", size, size, iterations,
                seconds, 1000.0 * seconds / iterations, param.volume);
}
