#pragma once
#include <string>

class SurfaceWriter {
public:
    explicit SurfaceWriter(const std::string& surface_path);

    // Overwrite surface/index.html entirely.
    void replace(const std::string& html);

    // Inject a <script> block (wrapped in try/catch) before </body>.
    // If no </body>, appends at end.
    void augment(const std::string& code, int turn, const std::string& persona);

private:
    void atomic_write(const std::string& content);

    std::string surface_path_;
    std::string temp_path_;
};
