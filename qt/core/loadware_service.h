#pragma once
#include "core/types.h"
#include <string>
#include <vector>

// UI depends on this interface, not on the Python command line.
// A FakeLoadwareService can be injected in tests.
class LoadwareService {
public:
    virtual ~LoadwareService() = default;
    virtual std::vector<Pkg> list() = 0;
    virtual bool install(const std::string& file, std::string* error = nullptr) = 0;
    virtual bool rollback(const std::string& name, std::string* error = nullptr) = 0;
};

class PythonLoadwareService : public LoadwareService {
public:
    explicit PythonLoadwareService(std::string script = "/opt/mr-hmi/bin/loadware.py",
                                   std::string repo = "/opt/mr-hmi/loadware/repo");
    std::vector<Pkg> list() override;
    bool install(const std::string& file, std::string* error = nullptr) override;
    bool rollback(const std::string& name, std::string* error = nullptr) override;
private:
    std::string script_;
    std::string repo_;
};
