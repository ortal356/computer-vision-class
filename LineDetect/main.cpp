#include <opencv2/opencv.hpp>

#include <algorithm>
#include <array>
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
constexpr double kScale = 6.0;      // the original image is only 108 x 48
constexpr int kCannyLow = 30;
constexpr int kCannyHigh = 90;
constexpr int kHoughThresh = 40;    // votes needed for HoughLines
constexpr double kMinSlotArea = 300.0;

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

// Draw an infinite (rho, theta) Hough line across the whole image.
void drawInfiniteLine(cv::Mat& image, double rho, double theta,
                      const cv::Scalar& color)
{
    const double a = std::cos(theta);
    const double b = std::sin(theta);
    const double x0 = a * rho;
    const double y0 = b * rho;
    const cv::Point p1(cvRound(x0 + 1000.0 * (-b)),
                       cvRound(y0 + 1000.0 * a));
    const cv::Point p2(cvRound(x0 - 1000.0 * (-b)),
                       cvRound(y0 - 1000.0 * a));
    cv::line(image, p1, p2, color, 2, cv::LINE_AA);
}

struct Segment
{
    cv::Point2f a;
    cv::Point2f b;
    double length = 0.0;
};

Segment makeSegment(const cv::Point2f& a, const cv::Point2f& b)
{
    Segment s;
    s.a = a;
    s.b = b;
    s.length = cv::norm(b - a);
    return s;
}

// Sort the four corners of a rotated rect into cyclic order.
std::array<cv::Point2f, 4> orderBox(const cv::Point2f points[4])
{
    std::array<cv::Point2f, 4> box{points[0], points[1], points[2], points[3]};
    cv::Point2f center(0.0f, 0.0f);
    for (const auto& p : box)
    {
        center += p;
    }
    center *= 0.25f;

    std::sort(box.begin(), box.end(), [center](const cv::Point2f& p,
                                               const cv::Point2f& q)
    {
        return std::atan2(p.y - center.y, p.x - center.x) <
               std::atan2(q.y - center.y, q.x - center.x);
    });
    return box;
}

std::array<Segment, 4> boxEdges(const std::array<cv::Point2f, 4>& box)
{
    std::array<Segment, 4> edges;
    for (int i = 0; i < 4; ++i)
    {
        edges[i] = makeSegment(box[i], box[(i + 1) % 4]);
    }
    return edges;
}

void drawSegment(cv::Mat& image, const Segment& s, const cv::Scalar& color)
{
    cv::line(image, s.a, s.b, color, 2, cv::LINE_AA);
}

void drawLabel(cv::Mat& image, const std::string& text)
{
    cv::putText(image, text, cv::Point(15, 32), cv::FONT_HERSHEY_SIMPLEX, 0.9,
                cv::Scalar(0, 0, 255), 2, cv::LINE_AA);
}
} // namespace

int main(int argc, char* argv[])
{
    fs::path imagePath = "part.jpg";
    bool showWindows = true;

    for (int i = 1; i < argc; ++i)
    {
        const std::string argument = argv[i];
        if (argument == "--no-window")
        {
            showWindows = false;
        }
        else
        {
            imagePath = argument;
        }
    }

    const cv::Mat source = readImage(imagePath);
    if (source.empty())
    {
        std::cerr << "Cannot read image: " << imagePath.string() << '\n';
        return 1;
    }

    // The original is tiny (108x48). Upscale first so line detection and the
    // final drawing are both clean and easy to look at.
    cv::Mat image;
    cv::resize(source, image, cv::Size(), kScale, kScale,
               cv::INTER_CUBIC);

    cv::Mat gray;
    cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    cv::Mat blurred;
    cv::GaussianBlur(gray, blurred, cv::Size(5, 5), 1.2);
    cv::Mat edges;
    cv::Canny(blurred, edges, kCannyLow, kCannyHigh);

    // ---------- Exercise 3: standard Hough line transform ----------
    std::vector<cv::Vec2f> lines;
    cv::HoughLines(edges, lines, 1.0, CV_PI / 180.0, kHoughThresh);

    cv::Mat twoLines = image.clone();
    const int lineCount = std::min<int>(2, static_cast<int>(lines.size()));
    for (int i = 0; i < lineCount; ++i)
    {
        drawInfiniteLine(twoLines, lines[i][0], lines[i][1],
                         cv::Scalar(0, 255, 255));
    }
    drawLabel(twoLines, "HoughLines: " + std::to_string(lineCount));

    // ---------- Exercise 4: five outline segments ----------
    cv::Mat binary;
    const double otsuValue = cv::threshold(
        blurred, binary, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);

    const cv::Mat kernel = cv::getStructuringElement(
        cv::MORPH_ELLIPSE, cv::Size(5, 5));
    cv::Mat partMask;
    cv::morphologyEx(binary, partMask, cv::MORPH_CLOSE, kernel);

    std::vector<std::vector<cv::Point>> partContours;
    cv::findContours(partMask.clone(), partContours, cv::RETR_EXTERNAL,
                     cv::CHAIN_APPROX_SIMPLE);

    if (partContours.empty())
    {
        std::cerr << "No part contour found\n";
        return 1;
    }

    const auto* outer = &partContours.front();
    for (const auto& contour : partContours)
    {
        if (cv::contourArea(contour) > cv::contourArea(*outer))
        {
            outer = &contour;
        }
    }

    // Fill the outer contour to remove the holes, so the inner slot can be
    // isolated from the dark background.
    cv::Mat filledPart = cv::Mat::zeros(blurred.size(), CV_8UC1);
    cv::drawContours(filledPart, std::vector<std::vector<cv::Point>>{*outer},
                     -1, cv::Scalar(255), cv::FILLED);

    cv::Mat dark;
    cv::threshold(blurred, dark, otsuValue, 255, cv::THRESH_BINARY_INV);
    cv::bitwise_and(dark, filledPart, dark);
    cv::morphologyEx(dark, dark, cv::MORPH_OPEN, kernel);

    std::vector<std::vector<cv::Point>> innerContours;
    cv::findContours(dark.clone(), innerContours, cv::RETR_EXTERNAL,
                     cv::CHAIN_APPROX_SIMPLE);

    const std::vector<cv::Point>* slot = nullptr;
    for (const auto& contour : innerContours)
    {
        if (cv::contourArea(contour) < kMinSlotArea)
        {
            continue;
        }
        if (slot == nullptr || cv::contourArea(contour) > cv::contourArea(*slot))
        {
            slot = &contour;
        }
    }

    if (slot == nullptr)
    {
        std::cerr << "No inner slot found\n";
        return 1;
    }

    cv::Point2f outerPoints[4];
    cv::Point2f slotPoints[4];
    cv::minAreaRect(*outer).points(outerPoints);
    cv::minAreaRect(*slot).points(slotPoints);
    const std::array<cv::Point2f, 4> outerBox = orderBox(outerPoints);
    const std::array<cv::Point2f, 4> slotBox = orderBox(slotPoints);

    const std::array<Segment, 4> outerEdges = boxEdges(outerBox);
    const std::array<Segment, 4> slotEdges = boxEdges(slotBox);

    std::array<int, 4> byLength{0, 1, 2, 3};
    std::sort(byLength.begin(), byLength.end(), [&outerEdges](int a, int b)
    {
        return outerEdges[a].length > outerEdges[b].length;
    });

    // The two longest edges are the top/bottom long sides. Of the remaining
    // two short sides, pick the one on the right (larger average x).
    const int longA = byLength[0];
    const int longB = byLength[1];
    int shortA = byLength[2];
    int shortB = byLength[3];
    const float shortAMidX = (outerEdges[shortA].a.x + outerEdges[shortA].b.x) / 2.0f;
    const float shortBMidX = (outerEdges[shortB].a.x + outerEdges[shortB].b.x) / 2.0f;
    const int rightShort = shortAMidX > shortBMidX ? shortA : shortB;

    std::array<int, 4> slotByLength{0, 1, 2, 3};
    std::sort(slotByLength.begin(), slotByLength.end(), [&slotEdges](int a, int b)
    {
        return slotEdges[a].length > slotEdges[b].length;
    });

    cv::Mat fiveLines = image.clone();
    const cv::Scalar yellow(0, 255, 255);
    drawSegment(fiveLines, outerEdges[longA], yellow);
    drawSegment(fiveLines, outerEdges[longB], yellow);
    drawSegment(fiveLines, outerEdges[rightShort], yellow);
    drawSegment(fiveLines, slotEdges[slotByLength[0]], yellow);
    drawSegment(fiveLines, slotEdges[slotByLength[1]], yellow);
    drawLabel(fiveLines, "5 lines");

    const fs::path outputDirectory = "output";
    fs::create_directories(outputDirectory);
    const bool saved =
        writeImage(outputDirectory / "01_canny.png", edges) &&
        writeImage(outputDirectory / "02_hough_lines.png", twoLines) &&
        writeImage(outputDirectory / "03_five_lines.png", fiveLines);

    if (!saved)
    {
        std::cerr << "Failed to save output images\n";
        return 1;
    }

    std::cout << "Otsu threshold: " << otsuValue << '\n'
              << "HoughLines: " << lineCount << " lines\n"
              << "Exercise 4: 5 outline segments\n";

    if (showWindows)
    {
        cv::imshow("canny", edges);
        cv::imshow("src (2 lines)", twoLines);
        cv::imshow("src (5 lines)", fiveLines);
        cv::waitKey(0);
        cv::destroyAllWindows();
    }

    return 0;
}
