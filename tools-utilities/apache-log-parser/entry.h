/*
author          Oliver Blaser
date            08.12.2025
copyright       MIT - Copyright (c) 2025 Oliver Blaser
*/

#ifndef IG_ENTRY_H
#define IG_ENTRY_H

#include <cstddef>
#include <cstdint>
#include <string>



namespace ___entry_cpp {

class Entry
{
public:
    enum FIELD_INDEX
    {
        FIDX_remoteHost = 0,
        FIDX_clientId,
        FIDX_userId,
        FIDX_timestampStr,
        FIDX_request,
        FIDX_resCode,
        FIDX_resSize,
        FIDX_reqReferer,
        FIDX_userAgent,
    };

    static constexpr char delimiter = 0x20; // space

public:
    Entry()
        : m_remoteHost(),
          m_clientId(),
          m_userId(),
          m_timestampStr(),
          m_reqMethod(),
          m_reqPath(),
          m_reqProtocol(),
          m_resCode(0),
          m_resSize(0),
          m_reqReferer(),
          m_userAgent()
    {}

    Entry(const std::string& line, size_t lineNo)
        : m_remoteHost(),
          m_clientId(),
          m_userId(),
          m_timestampStr(),
          m_reqMethod(),
          m_reqPath(),
          m_reqProtocol(),
          m_resCode(0),
          m_resSize(0),
          m_reqReferer(),
          m_userAgent()
    {
        this->parse(line, lineNo);
    }

    Entry(const std::string& remoteHost, const std::string& clientId, const std::string& userId, const std::string& timestampStr, const std::string& reqMethod,
          const std::string& reqPath, const std::string& reqProtocol, int resCode, size_t resSize, const std::string& reqReferer, const std::string& userAgent)
        : m_remoteHost(remoteHost),
          m_clientId(clientId),
          m_userId(userId),
          m_timestampStr(timestampStr),
          m_reqMethod(reqMethod),
          m_reqPath(reqPath),
          m_reqProtocol(reqProtocol),
          m_resCode(resCode),
          m_resSize(resSize),
          m_reqReferer(reqReferer),
          m_userAgent(userAgent)
    {}

    virtual ~Entry() {}

    void parse(const std::string& line, size_t lineNo);

    void clear();

    std::string serialise() const;
    std::string serialiseCsv() const;

    const std::string& remoteHost() const { return m_remoteHost; }
    const std::string& clientId() const { return m_clientId; }
    const std::string& userId() const { return m_userId; }
    const std::string& timestampStr() const { return m_timestampStr; }
    const std::string& reqMethod() const { return m_reqMethod; }
    const std::string& reqPath() const { return m_reqPath; }
    const std::string& reqProtocol() const { return m_reqProtocol; }
    int resCode() const { return m_resCode; }
    size_t resSize() const { return m_resSize; }
    const std::string& reqReferer() const { return m_reqReferer; }
    const std::string& userAgent() const { return m_userAgent; }

private:
    std::string m_remoteHost;
    std::string m_clientId;
    std::string m_userId;
    std::string m_timestampStr;
    std::string m_reqMethod;
    std::string m_reqPath;
    std::string m_reqProtocol;
    int m_resCode;
    size_t m_resSize;
    std::string m_reqReferer;
    std::string m_userAgent;
};

} // namespace ___entry_cpp

using namespace ___entry_cpp;



#endif // IG_ENTRY_H
