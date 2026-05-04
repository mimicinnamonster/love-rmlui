#pragma once

#include <RmlUi/Core.h>
#include <fstream>
#include <sstream>
#include <iostream>
#include <vector>
#include <unordered_map>
#include <memory>

class RmlUiFileInterface : public Rml::FileInterface {
public:
    void SetBaseDir(const std::string& dir) { baseDir = dir; }

    Rml::FileHandle Open(const Rml::String& path) override {
        std::string fullPath = baseDir + "/" + path;
        std::ifstream file(fullPath, std::ios::binary | std::ios::ate);
        if (!file.is_open()) return 0;

        std::streamsize size = file.tellg();
        file.seekg(0, std::ios::beg);

        std::vector<char> buffer(size);
        if (!file.read(buffer.data(), size)) return 0;

        auto data = std::make_unique<FileData>(std::move(buffer));
        Rml::FileHandle handle = (Rml::FileHandle)data.get();
        openFiles[handle] = std::move(data);
        return handle;
    }

    void Close(Rml::FileHandle file) override {
        openFiles.erase(file);
    }

    size_t Read(void* buffer, size_t size, Rml::FileHandle file) override {
        auto it = openFiles.find(file);
        if (it == openFiles.end()) return 0;

        FileData& fd = *it->second;
        size_t bytesToRead = std::min(size, fd.data.size() - fd.pos);
        memcpy(buffer, fd.data.data() + fd.pos, bytesToRead);
        fd.pos += bytesToRead;
        return bytesToRead;
    }

    bool Seek(Rml::FileHandle file, long offset, int origin) override {
        auto it = openFiles.find(file);
        if (it == openFiles.end()) return false;

        FileData& fd = *it->second;
        if (origin == SEEK_SET) fd.pos = offset;
        else if (origin == SEEK_END) fd.pos = fd.data.size() + offset;
        else if (origin == SEEK_CUR) fd.pos += offset;
        else return false;

        if (fd.pos < 0 || (size_t)fd.pos > fd.data.size()) return false;
        return true;
    }

    size_t Tell(Rml::FileHandle file) override {
        auto it = openFiles.find(file);
        if (it == openFiles.end()) return 0;
        return it->second->pos;
    }

    size_t Length(Rml::FileHandle file) override {
        auto it = openFiles.find(file);
        if (it == openFiles.end()) return 0;
        return it->second->data.size();
    }

private:
    std::string baseDir;

    struct FileData {
        std::vector<char> data;
        size_t pos = 0;
        FileData(std::vector<char> d) : data(std::move(d)) {}
    };

    std::unordered_map<Rml::FileHandle, std::unique_ptr<FileData>> openFiles;
};
