#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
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

// Repair each newly exposed region using an undistorted patch from the desk.
// Candidate offsets are scored along the visible outer boundary.
cv::Mat repairDesk(const cv::Mat& image, const cv::Mat& cleanup,
                   const cv::Mat& placedBook)
{
    cv::Mat exposed, notBook;
    cv::bitwise_not(placedBook, notBook);
    cv::bitwise_and(cleanup, notBook, exposed);
    cv::Mat result;
    cv::inpaint(image, cleanup, result, 7, cv::INPAINT_TELEA);
    const int tileSize = 160;
    for (int top = 0; top < image.rows; top += tileSize)
    {
      for (int left = 0; left < image.cols; left += tileSize)
      {
        const cv::Rect tile(left, top, std::min(tileSize, image.cols - left),
                            std::min(tileSize, image.rows - top));
        cv::Mat region = cv::Mat::zeros(exposed.size(), CV_8U);
        exposed(tile).copyTo(region(tile));
        if (cv::countNonZero(region) < 100)
            continue;
        cv::dilate(region, region, cv::getStructuringElement(
            cv::MORPH_ELLIPSE, cv::Size(9, 9)));
        cv::bitwise_and(region, notBook, region);
        cv::Mat expanded, boundary;
        cv::dilate(region, expanded, cv::getStructuringElement(
            cv::MORPH_ELLIPSE, cv::Size(21, 21)));
        boundary = (expanded != 0) & (region == 0) & (placedBook == 0);

        std::vector<cv::Point> pixels, edge;
        cv::findNonZero(region, pixels);
        cv::findNonZero(boundary, edge);
        if (pixels.empty() || edge.size() < 20)
            continue;
        const cv::Rect bounds = cv::boundingRect(pixels);
        double bestScore = std::numeric_limits<double>::max();
        cv::Point bestOffset;
        bool found = false;
        for (int dy = -image.rows / 2; dy <= image.rows / 2; dy += 20)
        {
            for (int dx = -image.cols / 2; dx <= image.cols / 2; dx += 20)
            {
                const cv::Rect sourceBounds = bounds + cv::Point(dx, dy);
                if ((sourceBounds & cv::Rect(0, 0, image.cols, image.rows)) != sourceBounds)
                    continue;
                bool valid = true;
                for (std::size_t i = 0; i < pixels.size(); i += 4)
                {
                    if (cleanup.at<uchar>(pixels[i] + cv::Point(dx, dy)))
                    {
                        valid = false;
                        break;
                    }
                }
                if (!valid)
                    continue;
                double score = 0.0;
                int samples = 0;
                for (std::size_t i = 0; i < edge.size(); i += 3)
                {
                    const cv::Point p = edge[i];
                    const cv::Point q = p + cv::Point(dx, dy);
                    if (q.x < 0 || q.y < 0 || q.x >= image.cols ||
                        q.y >= image.rows || cleanup.at<uchar>(q))
                        continue;
                    const cv::Vec3b a = result.at<cv::Vec3b>(p);
                    const cv::Vec3b b = image.at<cv::Vec3b>(q);
                    for (int channel = 0; channel < 3; ++channel)
                    {
                        const double difference = double(a[channel]) - b[channel];
                        score += difference * difference;
                    }
                    ++samples;
                }
                if (samples >= 20 && score / samples < bestScore)
                {
                    bestScore = score / samples;
                    bestOffset = cv::Point(dx, dy);
                    found = true;
                }
            }
        }
        if (!found)
            continue;
        cv::Mat shifted;
        const cv::Mat transform = (cv::Mat_<double>(2, 3) <<
            1, 0, -bestOffset.x, 0, 1, -bestOffset.y);
        cv::warpAffine(image, shifted, transform, image.size(), cv::INTER_LINEAR,
                       cv::BORDER_REFLECT);
        cv::seamlessClone(shifted, result, region,
                          cv::Point(bounds.x + bounds.width / 2,
                                    bounds.y + bounds.height / 2),
                          result, cv::NORMAL_CLONE);
      }
    }
    return result;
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
    std::vector<cv::Point> hull;
    cv::convexHull(bookContour, hull);
    const cv::RotatedRect bookRect = cv::minAreaRect(hull);
    const double bookAngle = correctionAngle(bookRect);
    cv::Mat fullMask = cv::Mat::zeros(book.size(), CV_8U);
    cv::fillConvexPoly(fullMask, hull, cv::Scalar(255));
    cv::Mat cleanup;
    cv::dilate(fullMask, cleanup, cv::getStructuringElement(
        cv::MORPH_ELLIPSE, cv::Size(121, 121)));

    const cv::Mat rotation = cv::getRotationMatrix2D(
        bookRect.center, bookAngle, 1.0);
    cv::Mat rotatedBook, rotatedMask;
    cv::warpAffine(book, rotatedBook, rotation, book.size(),
                   cv::INTER_LINEAR, cv::BORDER_CONSTANT);
    cv::warpAffine(fullMask, rotatedMask, rotation, book.size(),
                   cv::INTER_LINEAR, cv::BORDER_CONSTANT);
    cv::Mat hardMask;
    cv::threshold(rotatedMask, hardMask, 127, 255, cv::THRESH_BINARY);
    cv::Mat desk = repairDesk(book, cleanup, hardMask);

    // A soft contact shadow follows the new position, not the old book.
    cv::Mat shadow;
    const cv::Mat shadowShift = (cv::Mat_<double>(2, 3) << 1, 0, -18, 0, 1, 12);
    cv::warpAffine(hardMask, shadow, shadowShift, book.size());
    cv::GaussianBlur(shadow, shadow, cv::Size(0, 0), 13.0);
    cv::Mat bookResult = desk.clone();
    for (int y = 0; y < book.rows; ++y)
    {
        for (int x = 0; x < book.cols; ++x)
        {
            const float alpha = rotatedMask.at<uchar>(y, x) / 255.0f;
            const float shade = 1.0f - 0.48f * shadow.at<uchar>(y, x) / 255.0f;
            const cv::Vec3b foreground = rotatedBook.at<cv::Vec3b>(y, x);
            const cv::Vec3b background = desk.at<cv::Vec3b>(y, x);
            cv::Vec3b& destination = bookResult.at<cv::Vec3b>(y, x);
            for (int channel = 0; channel < 3; ++channel)
                destination[channel] = cv::saturate_cast<uchar>(
                    alpha * foreground[channel] + (1 - alpha) * shade * background[channel]);
        }
    }

    const fs::path outputDirectory = "output";
    fs::create_directories(outputDirectory);
    const bool ok =
        writeImage(outputDirectory / "01_photo_mask.png", photoMask) &&
        writeImage(outputDirectory / "02_photo_deskew.png", photoResult) &&
        writeImage(outputDirectory / "03_book_mask.png", bookMask) &&
        writeImage(outputDirectory / "04_book_deskew.png", bookResult) &&
        writeImage(outputDirectory / "05_book_cleanup_mask.png", cleanup) &&
        writeImage(outputDirectory / "06_book_repaired_desk.png", desk);

    if (!ok)
    {
        std::cerr << "Failed to save output images\n";
        return 1;
    }

    std::cout << "Photo skew angle: " << photoAngle << " deg\n"
              << "Book skew angle:  " << bookAngle << " deg\n"
              << "Saved 6 images to output/\n";

    if (showWindows)
    {
        cv::imshow("photo deskew", photoResult);
        cv::imshow("book deskew", bookResult);
        cv::waitKey(0);
        cv::destroyAllWindows();
    }

    return 0;
}
