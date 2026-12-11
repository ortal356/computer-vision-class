#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

cv::Mat readImage(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    const std::vector<unsigned char> bytes{
        std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    return cv::imdecode(bytes, cv::IMREAD_COLOR);
}

void saveImage(const fs::path& path, const cv::Mat& image)
{
    std::vector<unsigned char> bytes;
    if (!cv::imencode(".png", image, bytes))
        throw std::runtime_error("Cannot encode output image");
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    if (!output) throw std::runtime_error("Cannot write output image");
}

unsigned char gammaValue(unsigned char value, double gamma)
{
    const double normalized = value / 255.0;
    return cv::saturate_cast<unsigned char>(255.0 * std::pow(normalized, gamma));
}

// Exercise 1: visit every channel value and compute the power directly.
cv::Mat gammaPixel(const cv::Mat& source, double gamma)
{
    cv::Mat result(source.size(), source.type());
    const int valuesPerRow = source.cols * source.channels();
    for (int y = 0; y < source.rows; ++y)
    {
        const unsigned char* input = source.ptr<unsigned char>(y);
        unsigned char* output = result.ptr<unsigned char>(y);
        for (int x = 0; x < valuesPerRow; ++x)
            output[x] = gammaValue(input[x], gamma);
    }
    return result;
}

// Exercise 1: precompute 256 values and use each input byte as an index.
cv::Mat gammaLookup(const cv::Mat& source, double gamma)
{
    unsigned char table[256];
    for (int i = 0; i < 256; ++i)
        table[i] = gammaValue(static_cast<unsigned char>(i), gamma);
    cv::Mat result(source.size(), source.type());
    const int valuesPerRow = source.cols * source.channels();
    for (int y = 0; y < source.rows; ++y)
    {
        const unsigned char* input = source.ptr<unsigned char>(y);
        unsigned char* output = result.ptr<unsigned char>(y);
        for (int x = 0; x < valuesPerRow; ++x)
            output[x] = table[input[x]];
    }
    return result;
}

// Exercise 2: equalizeHist only accepts one channel; split BGR then merge.
cv::Mat equalizeBgr(const cv::Mat& source)
{
    std::vector<cv::Mat> channels;
    cv::split(source, channels);
    for (cv::Mat& channel : channels)
        cv::equalizeHist(channel, channel);
    cv::Mat result;
    cv::merge(channels, result);
    return result;
}

void selfTest()
{
    cv::Mat values(1, 256, CV_8UC1);
    for (int i = 0; i < 256; ++i)
        values.at<unsigned char>(0, i) = static_cast<unsigned char>(i);
    for (double gamma : {0.2, 0.5, 1.0, 2.0})
    {
        if (cv::norm(gammaPixel(values, gamma), gammaLookup(values, gamma),
                     cv::NORM_INF) != 0)
            throw std::runtime_error("Pixel and lookup gamma do not agree");
    }
    if (cv::norm(values, gammaPixel(values, 1.0), cv::NORM_INF) != 0)
        throw std::runtime_error("Gamma 1 should preserve input");
    cv::Mat reversed, half;
    cv::flip(values, reversed, 1);
    values.convertTo(half, CV_8U, 0.5);
    const std::vector<cv::Mat> inputChannels{values, reversed, half};
    cv::Mat color;
    cv::merge(inputChannels, color);
    if (cv::norm(gammaPixel(color, 0.2), gammaLookup(color, 0.2),
                 cv::NORM_INF) != 0)
        throw std::runtime_error("Color gamma methods do not agree");
    const cv::Mat equalized = equalizeBgr(color);
    std::vector<cv::Mat> channels;
    cv::split(equalized, channels);
    for (std::size_t i = 0; i < channels.size(); ++i)
    {
        cv::Mat expected;
        cv::equalizeHist(inputChannels[i], expected);
        if (cv::norm(channels[i], expected, cv::NORM_INF) != 0)
            throw std::runtime_error("BGR equalization test failed");
    }
}

int main(int argc, char* argv[])
{
    try
    {
        fs::path inputPath = "assets/face_comparison.png";
        const fs::path hiddenPath = "assets/hidden.jpg";
        double gamma = 0.5;
        const double hiddenGamma = 0.15;
        bool show = true;
        for (int i = 1; i < argc; ++i)
        {
            const std::string argument = argv[i];
            if (argument == "--no-window") show = false;
            else if (argument == "--gamma" && i + 1 < argc)
            {
                const std::string value = argv[++i];
                std::size_t parsed = 0;
                gamma = std::stod(value, &parsed);
                if (parsed != value.size()) throw std::runtime_error("Invalid gamma");
            }
            else if (argument == "--input" && i + 1 < argc)
                inputPath = fs::path(argv[++i]);
            else
                throw std::runtime_error("Usage: Week11Enhancement [--input image] [--gamma positive-number] [--no-window]");
        }
        if (!std::isfinite(gamma) || gamma <= 0.0)
            throw std::runtime_error("Gamma must be a positive finite number");
        selfTest();
        const cv::Mat image = readImage(inputPath);
        if (image.empty()) throw std::runtime_error("Cannot read input image");
        const cv::Mat hiddenImage = readImage(hiddenPath);
        if (hiddenImage.empty()) throw std::runtime_error("Cannot read hidden-text image");

        const cv::Mat pixelResult = gammaPixel(image, gamma);
        const cv::Mat lutResult = gammaLookup(image, gamma);
        const double maxDifference = cv::norm(pixelResult, lutResult, cv::NORM_INF);
        if (maxDifference != 0) throw std::runtime_error("Gamma methods differ");
        const cv::Mat equalized = equalizeBgr(image);
        const cv::Mat hiddenResult = gammaLookup(hiddenImage, hiddenGamma);

        const fs::path output = "output";
        fs::create_directories(output);
        saveImage(output / "01_gamma_pixel.png", pixelResult);
        saveImage(output / "02_gamma_lut.png", lutResult);
        saveImage(output / "03_equalized_bgr.png", equalized);
        saveImage(output / "04_hidden_revealed.png", hiddenResult);
        if (hiddenImage.cols >= 1200 && hiddenImage.rows >= 350)
        {
            cv::Mat zoomed;
            cv::resize(hiddenResult(cv::Rect(850, 235, 350, 115)),
                       zoomed, {}, 2.0, 2.0, cv::INTER_CUBIC);
            saveImage(output / "05_hidden_text_zoom.png", zoomed);
        }
        std::cout << "Self-tests passed. Face gamma: " << gamma
                  << "\nHidden-image gamma: " << hiddenGamma
                  << "\nPixel vs LUT maximum difference: " << maxDifference
                  << "\nSaved results to output/.\n";

        if (show)
        {
            cv::Mat originalPreview, gammaPreview, equalizedPreview, hiddenPreview;
            const double scale = std::min(1.0, 800.0 / image.cols);
            cv::resize(image, originalPreview, {}, scale, scale);
            cv::resize(lutResult, gammaPreview, {}, scale, scale);
            cv::resize(equalized, equalizedPreview, {}, scale, scale);
            const double hiddenScale = std::min(1.0, 800.0 / hiddenImage.cols);
            cv::resize(hiddenResult, hiddenPreview, {}, hiddenScale, hiddenScale);
            cv::imshow("Exercise 1 and 2 - source", originalPreview);
            cv::imshow("Exercise 1 - gamma", gammaPreview);
            cv::imshow("Exercise 2 - BGR equalization", equalizedPreview);
            cv::imshow("Exercise 3 - hidden text", hiddenPreview);
            cv::waitKey(0);
        }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
