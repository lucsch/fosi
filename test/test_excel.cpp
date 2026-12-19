#include <gtest/gtest.h>
#include <wx/filename.h>

#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "Excel.h"

namespace {

std::vector<unsigned char> ReadAll(const wxString& path) {
    std::ifstream in(path.fn_str(), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// BIFF2 file: BOF record (12 bytes), cell records, EOF record (4 bytes)
const size_t kBofSize = 12;
const size_t kEofSize = 4;
const size_t kNumberRecordSize = 4 + 6 + 8;  // header, row/col/attributes, double

}  // namespace

class ExcelFile : public ::testing::Test {
  protected:
    wxString m_path;

    void SetUp() override {
        m_path = wxFileName::CreateTempFileName("fosi-test");
        ASSERT_FALSE(m_path.IsEmpty());
    }
    void TearDown() override {
        wxRemoveFile(m_path);
    }
};

TEST_F(ExcelFile, WritesZeroValues) {
    Excel xls;
    ASSERT_TRUE(xls.Open(m_path.mb_str()));
    xls.Begin();
    xls.Write(2, 0, 0.0);
    xls.Write(2, 1, 1234.5);
    xls.End();
    xls.Close();

    std::vector<unsigned char> data = ReadAll(m_path);
    ASSERT_EQ(data.size(), kBofSize + 2 * kNumberRecordSize + kEofSize);

    // first record: NUMBER (0x0203), row 2, column 0, value 0.0
    const unsigned char* rec = &data[kBofSize];
    EXPECT_EQ(rec[0], 0x03);
    EXPECT_EQ(rec[1], 0x02);
    EXPECT_EQ(rec[4], 2);  // row (low byte)
    EXPECT_EQ(rec[6], 0);  // column (low byte)
    double value = -1.0;
    std::memcpy(&value, rec + 10, sizeof(double));
    EXPECT_EQ(value, 0.0);

    std::memcpy(&value, rec + kNumberRecordSize + 10, sizeof(double));
    EXPECT_EQ(value, 1234.5);
}

TEST(Excel, OpenFailureIsReported) {
    Excel xls;
    EXPECT_FALSE(xls.Open("/this/folder/does/not/exist/out.xls"));
    EXPECT_FALSE(xls.IsOpen());
    EXPECT_NE(std::strlen(xls.LastError()), 0u);
}
