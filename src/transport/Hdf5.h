#pragma once

#include <hdf5.h>

#include <stdexcept>
#include <string>
#include <vector>

namespace keff::transport::h5 {

class Handle {
public:
    Handle() = default;
    Handle(hid_t id, herr_t (*closer)(hid_t)) : id_(id), closer_(closer) {
        if (id_ < 0) throw std::runtime_error("HDF5 object could not be opened");
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& o) noexcept : id_(o.id_), closer_(o.closer_) { o.id_ = -1; }
    Handle& operator=(Handle&& o) noexcept {
        if (this != &o) {
            reset();
            id_ = o.id_;
            closer_ = o.closer_;
            o.id_ = -1;
        }
        return *this;
    }
    ~Handle() { reset(); }
    hid_t id() const { return id_; }
    operator hid_t() const { return id_; }

private:
    void reset() {
        if (id_ >= 0 && closer_) closer_(id_);
        id_ = -1;
    }
    hid_t id_ = -1;
    herr_t (*closer_)(hid_t) = nullptr;
};

inline Handle openFile(const std::string& path) {
    H5Eset_auto2(H5E_DEFAULT, nullptr, nullptr);
    return Handle(H5Fopen(path.c_str(), H5F_ACC_RDONLY, H5P_DEFAULT), H5Fclose);
}

inline Handle openGroup(hid_t parent, const std::string& name) { return Handle(H5Gopen2(parent, name.c_str(), H5P_DEFAULT), H5Gclose); }
inline Handle openDataset(hid_t parent, const std::string& name) { return Handle(H5Dopen2(parent, name.c_str(), H5P_DEFAULT), H5Dclose); }

inline bool exists(hid_t parent, const std::string& name) {
    const htri_t r = H5Lexists(parent, name.c_str(), H5P_DEFAULT);
    return r > 0;
}

inline bool hasAttribute(hid_t obj, const std::string& name) { return H5Aexists(obj, name.c_str()) > 0; }

inline std::vector<std::string> childNames(hid_t group) {
    H5G_info_t info;
    H5Gget_info(group, &info);
    std::vector<std::string> names;
    for (hsize_t i = 0; i < info.nlinks; ++i) {
        const auto len = H5Lget_name_by_idx(group, ".", H5_INDEX_NAME, H5_ITER_INC, i, nullptr, 0, H5P_DEFAULT);
        std::string name(static_cast<std::size_t>(len), '\0');
        H5Lget_name_by_idx(group, ".", H5_INDEX_NAME, H5_ITER_INC, i, name.data(), static_cast<std::size_t>(len) + 1, H5P_DEFAULT);
        names.push_back(name);
    }
    return names;
}

inline std::string objectName(hid_t obj) {
    const auto len = H5Iget_name(obj, nullptr, 0);
    std::string name(static_cast<std::size_t>(len), '\0');
    H5Iget_name(obj, name.data(), static_cast<std::size_t>(len) + 1);
    return name;
}

inline std::vector<hsize_t> shapeOf(hid_t dataspaceOwner, bool isAttribute) {
    Handle space(isAttribute ? H5Aget_space(dataspaceOwner) : H5Dget_space(dataspaceOwner), H5Sclose);
    const int rank = H5Sget_simple_extent_ndims(space);
    std::vector<hsize_t> dims(static_cast<std::size_t>(rank));
    if (rank > 0) H5Sget_simple_extent_dims(space, dims.data(), nullptr);
    return dims;
}

inline std::size_t countOf(const std::vector<hsize_t>& dims) {
    std::size_t n = 1;
    for (hsize_t d : dims) n *= static_cast<std::size_t>(d);
    return n;
}

inline double attrDouble(hid_t obj, const std::string& name, double fallback = 0.0) {
    if (!hasAttribute(obj, name)) return fallback;
    Handle a(H5Aopen(obj, name.c_str(), H5P_DEFAULT), H5Aclose);
    double v = fallback;
    H5Aread(a, H5T_NATIVE_DOUBLE, &v);
    return v;
}

inline int attrInt(hid_t obj, const std::string& name, int fallback = 0) {
    if (!hasAttribute(obj, name)) return fallback;
    Handle a(H5Aopen(obj, name.c_str(), H5P_DEFAULT), H5Aclose);
    int v = fallback;
    H5Aread(a, H5T_NATIVE_INT, &v);
    return v;
}

inline std::vector<int> attrInts(hid_t obj, const std::string& name, std::vector<hsize_t>* dims = nullptr) {
    Handle a(H5Aopen(obj, name.c_str(), H5P_DEFAULT), H5Aclose);
    const std::vector<hsize_t> d = shapeOf(a, true);
    std::vector<int> out(countOf(d));
    if (!out.empty()) H5Aread(a, H5T_NATIVE_INT, out.data());
    if (dims) *dims = d;
    return out;
}

inline std::vector<double> attrDoubles(hid_t obj, const std::string& name) {
    Handle a(H5Aopen(obj, name.c_str(), H5P_DEFAULT), H5Aclose);
    const std::vector<hsize_t> d = shapeOf(a, true);
    std::vector<double> out(countOf(d));
    if (!out.empty()) H5Aread(a, H5T_NATIVE_DOUBLE, out.data());
    return out;
}

inline std::string attrString(hid_t obj, const std::string& name) {
    if (!hasAttribute(obj, name)) return {};
    Handle a(H5Aopen(obj, name.c_str(), H5P_DEFAULT), H5Aclose);
    Handle type(H5Aget_type(a), H5Tclose);
    if (H5Tis_variable_str(type) > 0) {
        char* raw = nullptr;
        Handle mem(H5Tcopy(H5T_C_S1), H5Tclose);
        H5Tset_size(mem, H5T_VARIABLE);
        H5Aread(a, mem, &raw);
        std::string s = raw ? raw : "";
        if (raw) H5free_memory(raw);
        return s;
    }
    const std::size_t size = H5Tget_size(type);
    std::vector<char> buffer(size + 1, '\0');
    Handle mem(H5Tcopy(type), H5Tclose);
    H5Aread(a, mem, buffer.data());
    std::string s(buffer.data());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
    return s;
}

struct Array {
    std::vector<double> data;
    std::vector<hsize_t> dims;

    std::size_t rows() const { return dims.empty() ? 0 : static_cast<std::size_t>(dims[0]); }
    std::size_t cols() const { return dims.size() < 2 ? 1 : static_cast<std::size_t>(dims[1]); }
    double at(std::size_t r, std::size_t c) const { return data[r * cols() + c]; }
};

inline Array readDataset(hid_t dataset) {
    Array a;
    a.dims = shapeOf(dataset, false);
    a.data.resize(countOf(a.dims));
    if (!a.data.empty()) H5Dread(dataset, H5T_NATIVE_DOUBLE, H5S_ALL, H5S_ALL, H5P_DEFAULT, a.data.data());
    return a;
}

inline Array readDataset(hid_t parent, const std::string& name) {
    Handle d = openDataset(parent, name);
    return readDataset(d);
}

inline std::vector<double> readVector(hid_t parent, const std::string& name) { return readDataset(parent, name).data; }

inline double readScalar(hid_t parent, const std::string& name) {
    const Array a = readDataset(parent, name);
    return a.data.empty() ? 0.0 : a.data[0];
}

inline bool readBool(hid_t parent, const std::string& name) {
    Handle d = openDataset(parent, name);
    signed char value = 0;
    H5Dread(d, H5T_NATIVE_SCHAR, H5S_ALL, H5S_ALL, H5P_DEFAULT, &value);
    return value != 0;
}

inline std::vector<std::string> attrStrings(hid_t obj, const std::string& name) {
    std::vector<std::string> out;
    if (!hasAttribute(obj, name)) return out;
    Handle a(H5Aopen(obj, name.c_str(), H5P_DEFAULT), H5Aclose);
    Handle type(H5Aget_type(a), H5Tclose);
    Handle space(H5Aget_space(a), H5Sclose);
    const hssize_t count = H5Sget_simple_extent_npoints(space);
    if (count <= 0) return out;
    if (H5Tis_variable_str(type) > 0) {
        std::vector<char*> raw(static_cast<std::size_t>(count), nullptr);
        Handle mem(H5Tcopy(H5T_C_S1), H5Tclose);
        H5Tset_size(mem, H5T_VARIABLE);
        H5Aread(a, mem, raw.data());
        for (char* r : raw) {
            out.emplace_back(r ? r : "");
            if (r) H5free_memory(r);
        }
        return out;
    }
    const std::size_t size = H5Tget_size(type);
    std::vector<char> buffer(size * static_cast<std::size_t>(count) + 1, '\0');
    Handle mem(H5Tcopy(type), H5Tclose);
    H5Aread(a, mem, buffer.data());
    for (hssize_t i = 0; i < count; ++i) {
        std::string s(buffer.data() + static_cast<std::size_t>(i) * size, size);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
        out.push_back(s);
    }
    return out;
}

}
