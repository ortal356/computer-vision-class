#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
constexpr int kBorderIgnore = 8;   // ignore the thin black frame in photo.png
constexpr int kBorderPaint = 4;    // repaint this frame white before rotating

cv::Mat readImage(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        return {};
    }

    const std::vector<unsigned char> bytes{
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()};
    return cv::imdecode(bytes, cv::IMREAD_COLOR);
}

bool writeImage(const fs::path& path, const cv::Mat& image)
{
    std::vector<unsigned char> bytes;
    if (!cv::imencode(".png", image, bytes))
    {
        return false;
    }

    std::ofstream output(path, std::ios::binary);
    if (!output)
    {
        return false;
    }

    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    return output.good();
}

// OpenCV >= 4.5 returns a minAreaRect angle in [-90, 0). Folding it into
// [-45, 45] gives the rotation that makes the object axis aligned.
double correctionAngle(const cv::RotatedRect& rect)
{
    double angle = rect.angle;
    if (angle < -45.0)
    {
        angle += 90.0;
    }
    else if (angle > 45.0)
    {
        angle -= 90.0;
    }
    return angle;
}

std::vector<cv::Point> largestContour(const cv::Mat& mask)
{
    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(mask.clone(), contours, cv::RETR_EXTERNAL,
                     cv::CHAIN_APPROX_SIMPLE);
    if (contours.empty())
    {
        return {};
    }
    return *std::max_element(
        contours.begin(), contours.end(),
        [](const std::vector<cv::Point>& a, const std::vector<cv::Point>& b)
        {
            return cv::contourArea(a) < cv::contourArea(b);
        });
}

// Rigidly rotates the whole image and grows the canvas, so nothing is
// stretched. New corners are filled with white or edge replication.
cv::Mat rotateExpand(const cv::Mat& image, double angle, int borderMode,
                     const cv::Scalar& borderValue = cv::Scalar(255, 255, 255))
{
    const int width = image.cols;
    const int height = image.rows;
    cv::Mat matrix = cv::getRotationMatrix2D(
        cv::Point2f(width / 2.0f, height / 2.0f), angle, 1.0);

    const double cosValue = std::abs(matrix.at<double>(0, 0));
    const double sinValue = std::abs(matrix.at<double>(0, 1));
    const int newWidth = cvRound(height * sinValue + width * cosValue);
    const int newHeight = cvRound(height * cosValue + width * sinValue);

    matrix.at<double>(0, 2) += newWidth / 2.0 - width / 2.0;
    matrix.at<double>(1, 2) += newHeight / 2.0 - height / 2.0;

    cv::Mat rotated;
    cv::warpAffine(image, rotated, matrix, cv::Size(newWidth, newHeight),
                   cv::INTER_CUBIC, borderMode, borderValue);
    return rotated;
}

cv::Rect centeredCropRect(const cv::Size& size, const cv::Size& target)
{
    const int x = (size.width - target.width) / 2;
    const int y = (size.height - target.height) / 2;
    return cv::Rect(x, y, target.width, target.height);
}

cv::Mat cleanPhotoMask(const cv::Mat& image)
{
    cv::Mat gray;
    cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);

    cv::Mat mask;
    cv::threshold(gray, mask, 235, 255, cv::THRESH_BINARY_INV);

    // The source has a thin black border; blank it so the real photo wins.
    mask.rowRange(0, kBorderIgnore).setTo(0);
    mask.rowRange(mask.rows - kBorderIgnore, mask.rows).setTo(0);
    mask.colRange(0, kBorderIgnore).setTo(0);
    mask.colRange(mask.cols - kBorderIgnore, mask.cols).setTo(0);

    const cv::Mat kernel = cv::getStructuringElement(
        cv::MORPH_ELLIPSE, cv::Size(9, 9));
    cv::morphologyEx(mask, mask, cv::MORPH_CLOSE, kernel);
    return mask;
}

cv::Mat blueBookMask(const cv::Mat& image)
{
    cv::Mat hsv;
    cv::cvtColor(image, hsv, cv::COLOR_BGR2HSV);

    cv::Mat mask;
    cv::inRange(hsv, cv::Scalar(90, 80, 50), cv::Scalar(135, 255, 255),
                mask);

    cv::Mat openKernel = cv::getStructuringElement(
        cv::MORPH_ELLIPSE, cv::Size(7, 7));
    cv::Mat closeKernel = cv::getStructuringElement(
        cv::MORPH_ELLIPSE, cv::Size(15, 15));
    cv::morphologyEx(mask, mask, cv::MORPH_OPEN, openKernel);
    cv::morphologyEx(mask, mask, cv::MORPH_CLOSE, closeKernel);
    return mask;
}

} // namespace

int main(int argc, char* argv[])
{
    fs::path photoPath = "photo.png";
    fs::path bookPath = "book.jpg";
    bool showWindows = true;

    std::vector<fs::path*> positional{&photoPath, &bookPath};
    std::size_t positionalIndex = 0;
    for (int i = 1; i < argc; ++i)
    {
        const std::string argument = argv[i];
        if (argument == "--no-window")
        {
            showWindows = false;
        }
        else if (positionalIndex < positional.size())
        {
            *positional[positionalIndex] = argument;
            ++positionalIndex;
        }
    }

    const cv::Mat photo = readImage(photoPath);
    const cv::Mat book = readImage(bookPath);
    if (photo.empty() || book.empty())
    {
        std::cerr << "Cannot read photo.png or book.jpg\n";
        return 1;
    }

    // ---------- Image 1: photo on a white background ----------
    cv::Mat photoMask = cleanPhotoMask(photo);
    const std::vector<cv::Point> photoContour = largestContour(photoMask);
    if (photoContour.empty())
    {
        std::cerr << "No photo contour found\n";
        return 1;
    }
    const double photoAngle =
        correctionAngle(cv::minAreaRect(photoContour));

    cv::Mat cleanPhoto = photo.clone();
    cleanPhoto.rowRange(0, kBorderPaint).setTo(cv::Scalar(255, 255, 255));
    cleanPhoto.rowRange(cleanPhoto.rows - kBorderPaint, cleanPhoto.rows)
        .setTo(cv::Scalar(255, 255, 255));
    cleanPhoto.colRange(0, kBorderPaint).setTo(cv::Scalar(255, 255, 255));
    cleanPhoto.colRange(cleanPhoto.cols - kBorderPaint, cleanPhoto.cols)
        .setTo(cv::Scalar(255, 255, 255));

    const cv::Mat photoResult =
        rotateExpand(cleanPhoto, photoAngle, cv::BORDER_CONSTANT,
                     cv::Scalar(255, 255, 255));

    // ---------- Image 2: blue book on a wooden desk ----------
    cv::Mat bookMask = blueBookMask(book);
    const std::vector<cv::Point> bookContour = largestContour(bookMask);
    if (bookContour.empty())
    {
        std::cerr << "No book contour found\n";
        return 1;
    }
    const double bookAngle =
        correctionAngle(cv::minAreaRect(bookContour));

    cv::Mat bookRotated =
        rotateExpand(book, bookAngle, cv::BORDER_REPLICATE);

    // Center-crop back to the original size. The whole crop is made of real
    // wooden background pixels, so the background is not stretched at all.
    const cv::Rect crop = centeredCropRect(bookRotated.size(), book.size());
    const cv::Mat bookResult = bookRotated(crop).clone();

    const fs::path outputDirectory = "output";
    fs::create_directories(outputDirectory);
    const bool ok =
        writeImage(outputDirectory / "01_photo_mask.png", photoMask) &&
        writeImage(outputDirectory / "02_photo_deskew.png", photoResult) &&
        writeImage(outputDirectory / "03_book_mask.png", bookMask) &&
        writeImage(outputDirectory / "04_book_deskew.png", bookResult);

    if (!ok)
    {
        std::cerr << "Failed to save output images\n";
        return 1;
    }

    std::cout << "Photo skew angle: " << photoAngle << " deg\n"
              << "Book skew angle:  " << bookAngle << " deg\n"
              << "Saved 4 images to output/\n";

    if (showWindows)
    {
        cv::imshow("photo deskew", photoResult);
        cv::imshow("book deskew", bookResult);
        cv::waitKey(0);
        cv::destroyAllWindows();
    }

    return 0;
}
