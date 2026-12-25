#include "rmtsensing/io.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>

#ifdef RMT_HAS_LIBTIFF
#include <tiffio.h>

namespace {

const TIFFFieldInfo kGeoTiffFields[] = {
    {33550, -1, -1, TIFF_DOUBLE, FIELD_CUSTOM, 1, 1, const_cast<char*>("ModelPixelScaleTag")},
    {33922, -1, -1, TIFF_DOUBLE, FIELD_CUSTOM, 1, 1, const_cast<char*>("ModelTiepointTag")},
    {34735, -1, -1, TIFF_SHORT, FIELD_CUSTOM, 1, 1, const_cast<char*>("GeoKeyDirectoryTag")},
};

TIFFExtendProc g_parent_extender = nullptr;

void register_geotiff_tags(TIFF* tif) {
    TIFFMergeFieldInfo(tif, kGeoTiffFields, sizeof(kGeoTiffFields) / sizeof(kGeoTiffFields[0]));
    if (g_parent_extender) {
        g_parent_extender(tif);
    }
}

void ensure_geotiff_tags_registered() {
    static bool registered = false;
    if (!registered) {
        g_parent_extender = TIFFSetTagExtender(register_geotiff_tags);
        registered = true;
    }
}

} // namespace
#endif

namespace rmtsensing {

namespace {

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return s;
}

std::string sidecar_path_for(const std::string& image_path) { return image_path + ".meta.json"; }

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char ch : s) {
        if (ch == '\\')
            out += "\\\\";
        else if (ch == '"')
            out += "\\\"";
        else if (ch == '\n')
            out += "\\n";
        else if (ch == '\r')
            out += "\\r";
        else if (ch == '\t')
            out += "\\t";
        else
            out += ch;
    }
    return out;
}

// Extraction simple d'une cle JSON plate ("key": value) pour garder zero dependance externe.
std::optional<std::string> extract_json_string(const std::string& content, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    auto pos = content.find(needle);
    if (pos == std::string::npos) return std::nullopt;
    pos = content.find(':', pos + needle.size());
    if (pos == std::string::npos) return std::nullopt;
    pos = content.find('"', pos + 1);
    if (pos == std::string::npos) return std::nullopt;
    std::string val;
    for (std::size_t i = pos + 1; i < content.size(); ++i) {
        if (content[i] == '\\' && i + 1 < content.size()) {
            val += content[++i];
        } else if (content[i] == '"') {
            return val;
        } else {
            val += content[i];
        }
    }
    return std::nullopt;
}

std::optional<double> extract_json_number(const std::string& content, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    auto pos = content.find(needle);
    if (pos == std::string::npos) return std::nullopt;
    pos = content.find(':', pos + needle.size());
    if (pos == std::string::npos) return std::nullopt;
    ++pos;
    while (pos < content.size() && std::isspace(static_cast<unsigned char>(content[pos])))
        ++pos;
    if (pos >= content.size()) return std::nullopt;
    if (content.compare(pos, 4, "null") == 0) return std::nullopt;
    try {
        std::size_t consumed = 0;
        const double v = std::stod(content.substr(pos), &consumed);
        if (consumed > 0) return v;
    } catch (...) {
        return std::nullopt;
    }
    return std::nullopt;
}

#pragma pack(push, 1)
struct BmpFileHeader {
    std::uint16_t type = 0x4D42;
    std::uint32_t size = 0;
    std::uint16_t reserved1 = 0;
    std::uint16_t reserved2 = 0;
    std::uint32_t offset = 54;
};

struct BmpInfoHeader {
    std::uint32_t size = 40;
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::uint16_t planes = 1;
    std::uint16_t bit_count = 24;
    std::uint32_t compression = 0;
    std::uint32_t image_size = 0;
    std::int32_t x_ppm = 2835;
    std::int32_t y_ppm = 2835;
    std::uint32_t clr_used = 0;
    std::uint32_t clr_important = 0;
};
#pragma pack(pop)

SatelliteImage load_bmp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Impossible d'ouvrir le fichier BMP : " + path);

    BmpFileHeader fh{};
    BmpInfoHeader ih{};
    in.read(reinterpret_cast<char*>(&fh), sizeof(fh));
    in.read(reinterpret_cast<char*>(&ih), sizeof(ih));
    if (!in || fh.type != 0x4D42) {
        throw std::runtime_error("En-tete BMP invalide : " + path);
    }
    if (ih.bit_count != 24 || ih.compression != 0) {
        throw std::runtime_error("Seuls les BMP 24-bit non compresses sont supportes : " + path);
    }
    const std::size_t w = static_cast<std::size_t>(ih.width);
    const bool top_down = ih.height < 0;
    const std::size_t h = static_cast<std::size_t>(top_down ? -ih.height : ih.height);
    const std::size_t row_bytes = ((w * 3 + 3) / 4) * 4;

    in.seekg(static_cast<std::streamoff>(fh.offset), std::ios::beg);
    std::vector<std::uint8_t> row(row_bytes);
    SatelliteImage img(w, h, 3);
    for (std::size_t r = 0; r < h; ++r) {
        in.read(reinterpret_cast<char*>(row.data()), static_cast<std::streamsize>(row_bytes));
        const std::size_t dst_r = top_down ? r : (h - 1 - r);
        for (std::size_t c = 0; c < w; ++c) {
            img.at(0, dst_r, c) = static_cast<float>(row[c * 3 + 2]); // R
            img.at(1, dst_r, c) = static_cast<float>(row[c * 3 + 1]); // G
            img.at(2, dst_r, c) = static_cast<float>(row[c * 3 + 0]); // B
        }
    }
    img.ensure_default_band_metadata();
    return img;
}

void save_bmp(const SatelliteImage& img, const std::string& path) {
    const std::size_t w = img.width();
    const std::size_t h = img.height();
    const std::size_t row_bytes = ((w * 3 + 3) / 4) * 4;

    BmpFileHeader fh{};
    BmpInfoHeader ih{};
    ih.width = static_cast<std::int32_t>(w);
    ih.height = static_cast<std::int32_t>(h);
    ih.image_size = static_cast<std::uint32_t>(row_bytes * h);
    fh.size = static_cast<std::uint32_t>(sizeof(fh) + sizeof(ih) + ih.image_size);

    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Impossible d'ecrire le fichier BMP : " + path);
    out.write(reinterpret_cast<const char*>(&fh), sizeof(fh));
    out.write(reinterpret_cast<const char*>(&ih), sizeof(ih));

    const auto rgb = img.to_rgb8(0.0f, 255.0f);
    std::vector<std::uint8_t> row(row_bytes, 0);
    for (std::size_t r = 0; r < h; ++r) {
        const std::size_t src_r = h - 1 - r;
        for (std::size_t c = 0; c < w; ++c) {
            const std::size_t idx = (src_r * w + c) * 3;
            row[c * 3 + 0] = rgb[idx + 2]; // B
            row[c * 3 + 1] = rgb[idx + 1]; // G
            row[c * 3 + 2] = rgb[idx + 0]; // R
        }
        out.write(reinterpret_cast<const char*>(row.data()),
                  static_cast<std::streamsize>(row_bytes));
    }
}

std::string next_pnm_token(std::istream& in) {
    std::string token;
    while (in >> token) {
        if (!token.empty() && token[0] == '#') {
            std::string dummy;
            std::getline(in, dummy);
            continue;
        }
        return token;
    }
    return {};
}

SatelliteImage load_pnm(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Impossible d'ouvrir le fichier PNM : " + path);
    const std::string magic = next_pnm_token(in);
    const std::size_t w = static_cast<std::size_t>(std::stoul(next_pnm_token(in)));
    const std::size_t h = static_cast<std::size_t>(std::stoul(next_pnm_token(in)));
    const int max_val = std::stoi(next_pnm_token(in));
    in.get(); // un caractere d'espacement apres max_val
    const float scale =
        (max_val > 0 && max_val != 255) ? (255.0f / static_cast<float>(max_val)) : 1.0f;

    if (magic == "P5") {
        std::vector<std::uint8_t> buf(w * h);
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        SatelliteImage img(w, h, 1);
        for (std::size_t i = 0; i < w * h; ++i) {
            img.raw_data()[i] = static_cast<float>(buf[i]) * scale;
        }
        img.ensure_default_band_metadata();
        return img;
    }
    if (magic == "P6") {
        std::vector<std::uint8_t> buf(w * h * 3);
        in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        SatelliteImage img(w, h, 3);
        for (std::size_t r = 0; r < h; ++r) {
            for (std::size_t c = 0; c < w; ++c) {
                const std::size_t idx = (r * w + c) * 3;
                img.at(0, r, c) = static_cast<float>(buf[idx + 0]) * scale;
                img.at(1, r, c) = static_cast<float>(buf[idx + 1]) * scale;
                img.at(2, r, c) = static_cast<float>(buf[idx + 2]) * scale;
            }
        }
        img.ensure_default_band_metadata();
        return img;
    }
    throw std::runtime_error("Format PNM non supporte : " + magic);
}

void save_pnm(const SatelliteImage& img, const std::string& path, bool grayscale) {
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Impossible d'ecrire le fichier PNM : " + path);
    if (grayscale || img.band_count() == 1) {
        out << "P5\n" << img.width() << " " << img.height() << "\n255\n";
        const float* ptr = img.band_data(0);
        std::vector<std::uint8_t> buf(img.pixel_count());
        for (std::size_t i = 0; i < buf.size(); ++i) {
            buf[i] = static_cast<std::uint8_t>(std::lround(std::clamp(ptr[i], 0.0f, 255.0f)));
        }
        out.write(reinterpret_cast<const char*>(buf.data()),
                  static_cast<std::streamsize>(buf.size()));
    } else {
        out << "P6\n" << img.width() << " " << img.height() << "\n255\n";
        const auto rgb = img.to_rgb8(0.0f, 255.0f);
        out.write(reinterpret_cast<const char*>(rgb.data()),
                  static_cast<std::streamsize>(rgb.size()));
    }
}

#ifdef RMT_HAS_LIBTIFF
SatelliteImage load_geotiff(const std::string& path) {
    ensure_geotiff_tags_registered();
    TIFF* tif = TIFFOpen(path.c_str(), "r");
    if (!tif) throw std::runtime_error("Impossible d'ouvrir le GeoTIFF : " + path);

    std::uint32_t w = 0, h = 0;
    std::uint16_t spp = 1, bps = 8, sample_fmt = SAMPLEFORMAT_UINT;
    TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &w);
    TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &h);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLESPERPIXEL, &spp);
    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bps);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLEFORMAT, &sample_fmt);

    SatelliteImage img(w, h, spp);
    const tmsize_t scan_size = TIFFScanlineSize(tif);
    std::vector<std::uint8_t> line(static_cast<std::size_t>(scan_size));

    for (std::uint32_t r = 0; r < h; ++r) {
        if (TIFFReadScanline(tif, line.data(), r, 0) < 0) {
            TIFFClose(tif);
            throw std::runtime_error("Erreur de lecture de scanline TIFF : " + path);
        }
        for (std::uint32_t c = 0; c < w; ++c) {
            for (std::uint16_t b = 0; b < spp; ++b) {
                const std::size_t idx = static_cast<std::size_t>(c) * spp + b;
                float val = 0.0f;
                if (bps == 32 && sample_fmt == SAMPLEFORMAT_IEEEFP) {
                    std::memcpy(&val, line.data() + idx * sizeof(float), sizeof(float));
                } else if (bps == 16) {
                    std::uint16_t raw = 0;
                    std::memcpy(&raw, line.data() + idx * sizeof(std::uint16_t),
                                sizeof(std::uint16_t));
                    val = static_cast<float>(raw);
                } else {
                    val = static_cast<float>(line[idx]);
                }
                img.at(b, r, c) = val;
            }
        }
    }

    // Lecture facultative des tags GeoTIFF de base (ModelPixelScaleTag 33550, ModelTiepointTag
    // 33922, GeoKeyDirectoryTag 34735)
    std::uint16_t count = 0;
    double* dptr = nullptr;
    if (TIFFGetField(tif, 33550, &count, &dptr) == 1 && count >= 2 && dptr) {
        img.metadata().transform.pixel_size_x = dptr[0];
        img.metadata().transform.pixel_size_y = -std::abs(dptr[1]);
    }
    if (TIFFGetField(tif, 33922, &count, &dptr) == 1 && count >= 6 && dptr) {
        img.metadata().transform.origin_x = dptr[3];
        img.metadata().transform.origin_y = dptr[4];
    }
    std::uint16_t* kptr = nullptr;
    if (TIFFGetField(tif, 34735, &count, &kptr) == 1 && count >= 4 && kptr) {
        const std::uint16_t num_keys = kptr[3];
        for (std::uint16_t i = 0; i < num_keys && (4 + (i + 1) * 4) <= count; ++i) {
            const std::uint16_t key_id = kptr[4 + i * 4];
            const std::uint16_t value_offset = kptr[4 + i * 4 + 3];
            if (key_id == 2048 || key_id == 3072) { // GeographicTypeGeoKey / ProjectedCSTypeGeoKey
                img.metadata().projection.epsg_code = static_cast<int>(value_offset);
                img.metadata().projection.authority = "EPSG";
                img.metadata().projection.crs_name = "EPSG:" + std::to_string(value_offset);
            }
        }
    }

    TIFFClose(tif);
    img.ensure_default_band_metadata();
    return img;
}

void save_geotiff(const SatelliteImage& img, const std::string& path) {
    ensure_geotiff_tags_registered();
    TIFF* tif = TIFFOpen(path.c_str(), "w");
    if (!tif) throw std::runtime_error("Impossible d'ecrire le GeoTIFF : " + path);

    const std::uint32_t w = static_cast<std::uint32_t>(img.width());
    const std::uint32_t h = static_cast<std::uint32_t>(img.height());
    const std::uint16_t spp = static_cast<std::uint16_t>(img.band_count());

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, w);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, h);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, spp);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 32);
    TIFFSetField(tif, TIFFTAG_SAMPLEFORMAT, SAMPLEFORMAT_IEEEFP);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, spp >= 3 ? PHOTOMETRIC_RGB : PHOTOMETRIC_MINISBLACK);
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_NONE);

    // Enregistrement des tags GeoTIFF si disponibles
    const auto& tr = img.metadata().transform;
    double scale[3] = {std::abs(tr.pixel_size_x), std::abs(tr.pixel_size_y), 0.0};
    TIFFSetField(tif, 33550, 3, scale);
    double tiepoint[6] = {0.0, 0.0, 0.0, tr.origin_x, tr.origin_y, 0.0};
    TIFFSetField(tif, 33922, 6, tiepoint);

    if (img.metadata().projection.epsg_code > 0) {
        const std::uint16_t epsg = static_cast<std::uint16_t>(img.metadata().projection.epsg_code);
        const std::uint16_t key_id = (epsg == 4326) ? 2048 : 3072;
        const std::uint16_t model_type = (epsg == 4326) ? 2 : 1;
        std::uint16_t geokeys[12] = {1, 1, 0, 2, 1024, 0, 1, model_type, key_id, 0, 1, epsg};
        TIFFSetField(tif, 34735, 12, geokeys);
    }

    std::vector<float> line(static_cast<std::size_t>(w) * spp);
    for (std::uint32_t r = 0; r < h; ++r) {
        for (std::uint32_t c = 0; c < w; ++c) {
            for (std::uint16_t b = 0; b < spp; ++b) {
                line[static_cast<std::size_t>(c) * spp + b] = img.at(b, r, c);
            }
        }
        if (TIFFWriteScanline(tif, line.data(), r, 0) < 0) {
            TIFFClose(tif);
            throw std::runtime_error("Erreur d'ecriture de scanline TIFF : " + path);
        }
    }
    TIFFClose(tif);
}
#endif

} // namespace

ImageFormat detect_image_format(const std::string& path) {
    const auto ext = to_lower(std::filesystem::path(path).extension().string());
    if (ext == ".tif" || ext == ".tiff" || ext == ".geotiff") return ImageFormat::GeoTIFF;
    if (ext == ".bmp") return ImageFormat::BMP;
    if (ext == ".ppm") return ImageFormat::PPM;
    if (ext == ".pgm") return ImageFormat::PGM;
    return ImageFormat::BMP;
}

SatelliteImage load_image(const std::string& path, ImageFormat format) {
    if (format == ImageFormat::Auto) {
        format = detect_image_format(path);
    }

    SatelliteImage img;
    switch (format) {
    case ImageFormat::GeoTIFF:
#ifdef RMT_HAS_LIBTIFF
        img = load_geotiff(path);
        break;
#else
        throw std::runtime_error(
            "Support GeoTIFF desactive (recompiler avec libtiff / RMT_HAS_LIBTIFF) : " + path);
#endif
    case ImageFormat::BMP: img = load_bmp(path); break;
    case ImageFormat::PPM:
    case ImageFormat::PGM: img = load_pnm(path); break;
    default: throw std::runtime_error("Format d'image inconnu : " + path);
    }

    img.metadata().source_path = path;
    const std::string meta_path = sidecar_path_for(path);
    if (std::filesystem::exists(meta_path)) {
        const GeoMetadata sidecar = load_metadata_json(meta_path);
        if (!sidecar.sensor.empty()) img.metadata().sensor = sidecar.sensor;
        if (!sidecar.acquisition_date.empty())
            img.metadata().acquisition_date = sidecar.acquisition_date;
        if (!sidecar.product_id.empty()) img.metadata().product_id = sidecar.product_id;
        if (!sidecar.units.empty()) img.metadata().units = sidecar.units;
        img.metadata().sun_elevation_deg = sidecar.sun_elevation_deg;
        img.metadata().cloud_cover_percent = sidecar.cloud_cover_percent;
        img.metadata().earth_sun_distance_au = sidecar.earth_sun_distance_au;
        if (sidecar.projection.is_valid()) img.metadata().projection = sidecar.projection;
        if (!sidecar.transform.is_identity()) img.metadata().transform = sidecar.transform;
        if (sidecar.nodata.has_value()) img.metadata().nodata = sidecar.nodata;
        if (sidecar.bands.size() == img.band_count()) img.metadata().bands = sidecar.bands;
    }
    return img;
}

void save_image(const SatelliteImage& image, const std::string& path, ImageFormat format,
                bool write_metadata_sidecar) {
    if (format == ImageFormat::Auto) {
        format = detect_image_format(path);
    }

    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }

    switch (format) {
    case ImageFormat::GeoTIFF:
#ifdef RMT_HAS_LIBTIFF
        save_geotiff(image, path);
        break;
#else
        throw std::runtime_error(
            "Support GeoTIFF desactive (recompiler avec libtiff / RMT_HAS_LIBTIFF) : " + path);
#endif
    case ImageFormat::BMP: save_bmp(image, path); break;
    case ImageFormat::PPM: save_pnm(image, path, false); break;
    case ImageFormat::PGM: save_pnm(image, path, true); break;
    default: throw std::runtime_error("Format de sortie inconnu : " + path);
    }

    if (write_metadata_sidecar) {
        save_metadata_json(image.metadata(), sidecar_path_for(path));
    }
}

void save_metadata_json(const GeoMetadata& m, const std::string& json_path) {
    std::ofstream out(json_path);
    if (!out) throw std::runtime_error("Impossible d'ecrire les metadonnees JSON : " + json_path);

    out << std::setprecision(10);
    out << "{\n";
    out << "  \"sensor\": \"" << json_escape(m.sensor) << "\",\n";
    out << "  \"acquisition_date\": \"" << json_escape(m.acquisition_date) << "\",\n";
    out << "  \"product_id\": \"" << json_escape(m.product_id) << "\",\n";
    out << "  \"units\": \"" << json_escape(m.units) << "\",\n";
    out << "  \"sun_elevation_deg\": " << m.sun_elevation_deg << ",\n";
    out << "  \"cloud_cover_percent\": " << m.cloud_cover_percent << ",\n";
    out << "  \"earth_sun_distance_au\": " << m.earth_sun_distance_au << ",\n";
    if (m.nodata.has_value()) {
        out << "  \"nodata\": " << *m.nodata << ",\n";
    } else {
        out << "  \"nodata\": null,\n";
    }
    out << "  \"projection\": {\n";
    out << "    \"epsg_code\": " << m.projection.epsg_code << ",\n";
    out << "    \"crs_name\": \"" << json_escape(m.projection.crs_name) << "\",\n";
    out << "    \"authority\": \"" << json_escape(m.projection.authority) << "\",\n";
    out << "    \"proj_string\": \"" << json_escape(m.projection.proj_string) << "\"\n";
    out << "  },\n";
    out << "  \"transform\": {\n";
    out << "    \"origin_x\": " << m.transform.origin_x << ",\n";
    out << "    \"origin_y\": " << m.transform.origin_y << ",\n";
    out << "    \"pixel_size_x\": " << m.transform.pixel_size_x << ",\n";
    out << "    \"pixel_size_y\": " << m.transform.pixel_size_y << ",\n";
    out << "    \"rotation_x\": " << m.transform.rotation_x << ",\n";
    out << "    \"rotation_y\": " << m.transform.rotation_y << "\n";
    out << "  },\n";
    out << "  \"bands\": [\n";
    for (std::size_t i = 0; i < m.bands.size(); ++i) {
        const auto& b = m.bands[i];
        out << "    {\n";
        out << "      \"name\": \"" << json_escape(b.name) << "\",\n";
        out << "      \"type\": \"" << to_string(b.type) << "\",\n";
        out << "      \"center_wavelength_nm\": " << b.center_wavelength_nm << ",\n";
        out << "      \"bandwidth_nm\": " << b.bandwidth_nm << ",\n";
        out << "      \"radiometric_gain\": " << b.radiometric_gain << ",\n";
        out << "      \"radiometric_offset\": " << b.radiometric_offset << ",\n";
        out << "      \"solar_irradiance\": " << b.solar_irradiance << "\n";
        out << "    }" << (i + 1 < m.bands.size() ? "," : "") << "\n";
    }
    out << "  ]\n";
    out << "}\n";
}

GeoMetadata load_metadata_json(const std::string& json_path) {
    std::ifstream in(json_path);
    if (!in) throw std::runtime_error("Impossible de lire les metadonnees JSON : " + json_path);
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string c = ss.str();

    GeoMetadata m;
    if (auto v = extract_json_string(c, "sensor")) m.sensor = *v;
    if (auto v = extract_json_string(c, "acquisition_date")) m.acquisition_date = *v;
    if (auto v = extract_json_string(c, "product_id")) m.product_id = *v;
    if (auto v = extract_json_string(c, "units")) m.units = *v;
    if (auto v = extract_json_number(c, "sun_elevation_deg")) m.sun_elevation_deg = *v;
    if (auto v = extract_json_number(c, "cloud_cover_percent")) m.cloud_cover_percent = *v;
    if (auto v = extract_json_number(c, "earth_sun_distance_au")) m.earth_sun_distance_au = *v;
    if (auto v = extract_json_number(c, "nodata")) m.nodata = *v;

    if (auto v = extract_json_number(c, "epsg_code")) m.projection.epsg_code = static_cast<int>(*v);
    if (auto v = extract_json_string(c, "crs_name")) m.projection.crs_name = *v;
    if (auto v = extract_json_string(c, "authority")) m.projection.authority = *v;
    if (auto v = extract_json_string(c, "proj_string")) m.projection.proj_string = *v;

    if (auto v = extract_json_number(c, "origin_x")) m.transform.origin_x = *v;
    if (auto v = extract_json_number(c, "origin_y")) m.transform.origin_y = *v;
    if (auto v = extract_json_number(c, "pixel_size_x")) m.transform.pixel_size_x = *v;
    if (auto v = extract_json_number(c, "pixel_size_y")) m.transform.pixel_size_y = *v;
    if (auto v = extract_json_number(c, "rotation_x")) m.transform.rotation_x = *v;
    if (auto v = extract_json_number(c, "rotation_y")) m.transform.rotation_y = *v;

    return m;
}

} // namespace rmtsensing
