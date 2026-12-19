#include <gdal_priv.h>
#include <gtest/gtest.h>

#include <vector>

#include "core/demutil.h"

namespace {

const int kSize = 5;

// Square DEM of kSize x kSize pixels in memory (GDAL MEM driver)
class MemDem {
  public:
    explicit MemDem(const std::vector<float>& values) {
        GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("MEM");
        m_ds = driver->Create("", kSize, kSize, 1, GDT_Float32, nullptr);
        if (!values.empty()) {
            CPLErr err = Band()->RasterIO(GF_Write, 0, 0, kSize, kSize, const_cast<float*>(values.data()), kSize,
                                          kSize, GDT_Float32, 0, 0);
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
        std::vector<float> values(kSize * kSize);
        EXPECT_EQ(Band()->RasterIO(GF_Read, 0, 0, kSize, kSize, values.data(), kSize, kSize, GDT_Float32, 0, 0),
                  CE_None);
        return values;
    }

  private:
    GDALDataset* m_ds = nullptr;
};

std::vector<float> FlatDem(float z) {
    return std::vector<float>(kSize * kSize, z);
}

const int kCenter = 2 * kSize + 2;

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
