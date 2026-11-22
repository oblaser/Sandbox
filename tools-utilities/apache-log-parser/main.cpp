/*
author          Oliver Blaser
date            08.12.2025
copyright       MIT - Copyright (c) 2025 Oliver Blaser
*/

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>

#include "entry.h"
#include "filter.h"
#include "util/ansi-esc.h"
#include "util/macros.h"



#define OUTPUT_MODE_CONVERT (1) // only convert to CSV
#define OUTPUT_MODE_FILTER  (2) // filter and convert to CSV

#define OUTPUT_MODE OUTPUT_MODE_FILTER



#define CERR_ERR(_a) std::cerr << SGR_FG_BRED << "error:   " << SGR_FG_DEFAULT << _a << endl
#define CERR_WRN(_a) std::cerr << SGR_FG_BYELLOW << "warning: " << SGR_FG_DEFAULT << _a << endl



using std::cout;
using std::endl;



static void process(const Entry& entry);
static void postProcess();



int main(int argc, char** argv)
{
    if (argc < 2)
    {
        CERR_ERR("missing input file");
        return 1;
    }

    const char* const filename = argv[1];

    std::ifstream ifs(filename);

    if (!ifs.is_open())
    {
        CERR_ERR("failed to open file \"" << filename << "\"");
        return 1;
    }

    size_t lineIdx = 0;
    size_t lastErrLineIdx = SIZE_MAX;
    std::string line;

    do {
        // line number displayed by text editors
        const auto lineNo = lineIdx + 1;

        std::getline(ifs, line);

        if (ifs.fail())
        {
            CERR_ERR("failed to read line " << lineNo);
            lastErrLineIdx = lineIdx;
        }
        else
        {
            if (line.empty()) { CERR_WRN("line " << lineNo << " is empty"); }

            const Entry entry(line, lineNo);

            if (httpCodeIsInvalid(entry.resCode())) { CERR_WRN("invalid HTTP code " << entry.resCode() << " on line " << lineNo); }

            process(entry);
        }

        ++lineIdx;
    }
    while (!ifs.eof());

    if ((lineIdx - 1) == lastErrLineIdx) { std::cerr << "line " << lineIdx << " is the last line" << endl; }

    postProcess();

    return 0;
}



static inline void output(const Entry& e)
{
    // a output format switch could be added here

    // cout << e.serialise() << endl;
    cout << e.serialiseCsv() << endl;
}

#if (OUTPUT_MODE == OUTPUT_MODE_FILTER)
static EntryContainer allEntries;
static FilterSuccess filterSuccess;
static FilterNotSuccess filterNotSuccess;
static UniqueRemote uniqueRemote;
static UniqueRemoteUseragent uniqueRemoteUseragent;
static UniqueRemoteUseridUseragent_Success uniqueRemoteUseridUseragent_success;
static UniqueRemoteRequestCode uniqueRemoteRequestCode;
static UniqueRemote_Success uniqueRemote_success;

static FilteredContainer* const entryContainers[] = {
    &allEntries,
    &filterSuccess,
    &filterNotSuccess,
    &uniqueRemote,
    &uniqueRemoteUseragent,
    &uniqueRemoteUseridUseragent_success,
    &uniqueRemoteRequestCode,
    &uniqueRemote_success,
};
#endif // OUTPUT_MODE

void process(const Entry& entry)
{
#if (OUTPUT_MODE == OUTPUT_MODE_CONVERT)

    output(entry);

#elif (OUTPUT_MODE == OUTPUT_MODE_FILTER)

    for (size_t i = 0; i < SIZEOF_ARRAY(entryContainers); ++i) { entryContainers[i]->add(entry); }

#else // OUTPUT_MODE
#error "invalid OUTPUT_MODE"
#endif // OUTPUT_MODE
}

void postProcess()
{
#if (OUTPUT_MODE == OUTPUT_MODE_CONVERT)

    (void)0; // nop

#elif (OUTPUT_MODE == OUTPUT_MODE_FILTER)

#if 1
    const FilteredContainer& selectedFilter = uniqueRemoteRequestCode;

    for (const auto& e : selectedFilter.entries()) { output(e); }
#else
    for (const auto& e : allEntries.entries())
    {
        if (e.remoteHost() == "45.55.47.220") { output(e); }
    }
#endif

#else // OUTPUT_MODE
#error "invalid OUTPUT_MODE"
#endif // OUTPUT_MODE
}



//======================================================================================================================
// entry.cpp

namespace ___entry_cpp {

void Entry::parse(const std::string& line, size_t lineNo)
{
    size_t fieldIdx = 0;

    const char* p = line.data();
    const char* const end = (line.data() + line.size());

    auto processField = [&](std::string& value, char oq = 0, char cq = 0) {
        // if closing quote is not set use opening quote, if set
        if (oq && !cq) { cq = oq; }

        char endOfField = 0;

        // check and skip opening quote
        if (oq)
        {
            if (*p == oq)
            {
                ++p;
                endOfField = cq;
            }
            else
            {
                CERR_ERR("field " << fieldIdx << " on line " << lineNo << " is missing the opening quote '" << oq << "': <" << std::string(p).substr(0, 5)
                                  << ">");
                endOfField = Entry::delimiter;
            }
        }
        else { endOfField = Entry::delimiter; }

        // read field
        while ((p < end) && (*p != endOfField))
        {
            value += *p;
            ++p;
        }

        // skip closing quote
        if (endOfField != Entry::delimiter) { ++p; }

        ++fieldIdx;
        ++p; // skip delimiter
    };

    this->clear();

    while (p < end)
    {
        switch (fieldIdx)
        {
        case FIDX_remoteHost:
            processField(m_remoteHost);
            break;

        case FIDX_clientId:
            processField(m_clientId);
            break;

        case FIDX_userId:
            processField(m_userId);
            break;

        case FIDX_timestampStr:
            processField(m_timestampStr, '[', ']');
            break;

        case FIDX_request:
        {
            std::string value;
            processField(value, '"');

            const auto posA = value.find(' ', 0);
            const auto posB = value.find(' ', posA + 1);

            if ((posA == std::string::npos) || (posB == std::string::npos)) { CERR_ERR("failed to parse request \"" << value << "\" on line " << lineNo); }
            else
            {
                m_reqMethod = value.substr(0, posA);
                m_reqPath = value.substr(posA + 1, posB - posA - 1);
                m_reqProtocol = value.substr(posB + 1);
            }
        }
        break;

        case FIDX_resCode:
        {
            std::string value;
            processField(value);

            try
            {
                m_resCode = std::stoi(value);
            }
            catch (...)
            {
                CERR_ERR("failed to parse response code \"" << value << "\" on line " << lineNo);
            }
        }
        break;

        case FIDX_resSize:
        {
            std::string value;
            processField(value);

            try
            {
                m_resSize = std::stoull(value);
            }
            catch (...)
            {
                CERR_ERR("failed to parse response code \"" << value << "\" on line " << lineNo);
            }
        }
        break;

        case FIDX_reqReferer:
            processField(m_reqReferer, '"');
            break;

        case FIDX_userAgent:
            processField(m_userAgent, '"');
            break;

        default:
            CERR_ERR("unprocessed fields on line " << lineNo << ": " << p);
            p = end;
            break;
        }
    }

    if (fieldIdx <= FIDX_userAgent) { CERR_ERR("line " << lineNo << " ended on field index " << fieldIdx); }
}

void Entry::clear()
{
    m_remoteHost.clear();
    m_clientId.clear();
    m_userId.clear();
    m_timestampStr.clear();
    m_reqMethod.clear();
    m_reqPath.clear();
    m_reqProtocol.clear();
    m_resCode = 0;
    m_resSize = 0;
    m_reqReferer.clear();
    m_userAgent.clear();
}

std::string Entry::serialise() const
{
    std::string str = "";

    str += m_remoteHost + delimiter;
    str += m_clientId + delimiter;
    str += m_userId + delimiter;
    str += '[' + m_timestampStr + ']' + delimiter;
    str += '"' + m_reqMethod + ' ' + m_reqPath + ' ' + m_reqProtocol + '"' + delimiter;
    str += std::to_string(m_resCode) + delimiter;
    str += std::to_string(m_resSize) + delimiter;
    str += '"' + m_reqReferer + '"' + delimiter;
    str += '"' + m_userAgent + '"';

    return str;
}

std::string Entry::serialiseCsv() const
{
    constexpr char csvDelimiter = ',';

    std::string str = "";

    str += '"' + m_remoteHost + '"' + csvDelimiter;
    str += '"' + m_clientId + '"' + csvDelimiter;
    str += '"' + m_userId + '"' + csvDelimiter;
    str += '"' + m_timestampStr + '"' + csvDelimiter;
    str += '"' + m_reqMethod + '"' + csvDelimiter;
    str += '"' + m_reqPath + '"' + csvDelimiter;
    str += '"' + m_reqProtocol + '"' + csvDelimiter;
    str += std::to_string(m_resCode) + csvDelimiter;
    str += std::to_string(m_resSize) + csvDelimiter;
    str += '"' + m_reqReferer + '"' + csvDelimiter;
    str += '"' + m_userAgent + '"';

    return str;
}

} // namespace ___entry_cpp

// entry.cpp
//======================================================================================================================
