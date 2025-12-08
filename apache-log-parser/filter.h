/*
author          Oliver Blaser
date            08.12.2025
copyright       MIT - Copyright (c) 2025 Oliver Blaser
*/

#ifndef IG_FILTER_H
#define IG_FILTER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "entry.h"



static inline bool httpCodeIsInfo(int code) { return ((code >= 100) && (code < 200)); }
static inline bool httpCodeIsSuccess(int code) { return ((code >= 200) && (code < 300)); }
static inline bool httpCodeIsRedir(int code) { return ((code >= 300) && (code < 400)); }
static inline bool httpCodeIsClientErr(int code) { return ((code >= 400) && (code < 500)); }
static inline bool httpCodeIsServerErr(int code) { return ((code >= 500) && (code < 600)); }
static inline bool httpCodeIsInvalid(int code) { return ((code < 100) || (code >= 600)); }

static inline bool httpCodeIsInfo(const Entry& e) { return httpCodeIsInfo(e.resCode()); }
static inline bool httpCodeIsSuccess(const Entry& e) { return httpCodeIsSuccess(e.resCode()); }
static inline bool httpCodeIsRedir(const Entry& e) { return httpCodeIsRedir(e.resCode()); }
static inline bool httpCodeIsClientErr(const Entry& e) { return httpCodeIsClientErr(e.resCode()); }
static inline bool httpCodeIsServerErr(const Entry& e) { return httpCodeIsServerErr(e.resCode()); }
static inline bool httpCodeIsInvalid(const Entry& e) { return httpCodeIsInvalid(e.resCode()); }

static inline bool httpCodeIsNotInfo(const Entry& e) { return !httpCodeIsInfo(e.resCode()); }
static inline bool httpCodeIsNotSuccess(const Entry& e) { return !httpCodeIsSuccess(e.resCode()); }
static inline bool httpCodeIsNotRedir(const Entry& e) { return !httpCodeIsRedir(e.resCode()); }
static inline bool httpCodeIsNotClientErr(const Entry& e) { return !httpCodeIsClientErr(e.resCode()); }
static inline bool httpCodeIsNotServerErr(const Entry& e) { return !httpCodeIsServerErr(e.resCode()); }
static inline bool httpCodeIsValid(const Entry& e) { return !httpCodeIsInvalid(e.resCode()); }

static inline bool eqRemoteHost(const Entry& a, const Entry& b) { return (a.remoteHost() == b.remoteHost()); }
static inline bool eqClientId(const Entry& a, const Entry& b) { return (a.clientId() == b.clientId()); }
static inline bool eqUserId(const Entry& a, const Entry& b) { return (a.userId() == b.userId()); }
static inline bool eqTimestampStr(const Entry& a, const Entry& b) { return (a.timestampStr() == b.timestampStr()); }
static inline bool eqReqMethod(const Entry& a, const Entry& b) { return (a.reqMethod() == b.reqMethod()); }
static inline bool eqReqPath(const Entry& a, const Entry& b) { return (a.reqPath() == b.reqPath()); }
static inline bool eqReqProtocol(const Entry& a, const Entry& b) { return (a.reqProtocol() == b.reqProtocol()); }
static inline bool eqResCode(const Entry& a, const Entry& b) { return (a.resCode() == b.resCode()); }
static inline bool eqResSize(const Entry& a, const Entry& b) { return (a.resSize() == b.resSize()); }
static inline bool eqReqReferer(const Entry& a, const Entry& b) { return (a.reqReferer() == b.reqReferer()); }
static inline bool eqUserAgent(const Entry& a, const Entry& b) { return (a.userAgent() == b.userAgent()); }

static inline bool eqRequest(const Entry& a, const Entry& b) { return (eqReqMethod(a, b) && eqReqPath(a, b) && eqReqProtocol(a, b)); }



typedef bool (*fp_filter_t)(const Entry&);
typedef bool (*fp_cmpeq_t)(const Entry&, const Entry&);



class FilteredContainer
{
public:
    FilteredContainer()
        : m_entries()
    {}

    virtual ~FilteredContainer() {}

    virtual void add(const Entry& entry) = 0;

    const std::vector<Entry>& entries() const { return m_entries; }
    size_t size() const { return m_entries.size(); }

protected:
    std::vector<Entry> m_entries;
};

// unfiltered
class EntryContainer : public FilteredContainer
{
public:
    EntryContainer()
        : FilteredContainer()
    {}

    virtual ~EntryContainer() {}

    virtual void add(const Entry& entry) { m_entries.push_back(entry); }
};



template <fp_filter_t filter> class SimpleFilter : public FilteredContainer
{
public:
    SimpleFilter()
        : FilteredContainer()
    {}

    virtual ~SimpleFilter() {}

    virtual void add(const Entry& entry)
    {
        if (filter(entry)) { m_entries.push_back(entry); }
    }
};

template <fp_cmpeq_t cmpeq, fp_filter_t preFilter = nullptr> class Unique : public FilteredContainer
{
public:
    Unique()
        : FilteredContainer()
    {}

    virtual ~Unique() {}

    virtual void add(const Entry& entry)
    {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress"
        if (!preFilter || preFilter(entry))
        {
#pragma GCC diagnostic pop

            for (const auto& e : m_entries)
            {
                if (cmpeq(e, entry)) { return; }
            }

            m_entries.push_back(entry);
        }
    }
};

template <fp_cmpeq_t cmpeqA, fp_cmpeq_t cmpeqB, fp_filter_t preFilter = nullptr> class Unique2 : public FilteredContainer
{
public:
    Unique2()
        : FilteredContainer()
    {}

    virtual ~Unique2() {}

    virtual void add(const Entry& entry)
    {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress"
        if (!preFilter || preFilter(entry))
        {
#pragma GCC diagnostic pop

            for (const auto& e : m_entries)
            {
                if (cmpeqA(e, entry) && cmpeqB(e, entry)) { return; }
            }

            m_entries.push_back(entry);
        }
    }
};

template <fp_cmpeq_t cmpeqA, fp_cmpeq_t cmpeqB, fp_cmpeq_t cmpeqC, fp_filter_t preFilter = nullptr> class Unique3 : public FilteredContainer
{
public:
    Unique3()
        : FilteredContainer()
    {}

    virtual ~Unique3() {}

    virtual void add(const Entry& entry)
    {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress"
        if (!preFilter || preFilter(entry))

        {
#pragma GCC diagnostic pop

            for (const auto& e : m_entries)
            {
                if (cmpeqA(e, entry) && cmpeqB(e, entry) && cmpeqC(e, entry)) { return; }
            }

            m_entries.push_back(entry);
        }
    }
};



using FilterSuccess = SimpleFilter<httpCodeIsSuccess>;
using FilterNotSuccess = SimpleFilter<httpCodeIsNotSuccess>;

using UniqueRemote = Unique<eqRemoteHost>;
using UniqueRemoteUseragent = Unique2<eqRemoteHost, eqUserAgent>;
using UniqueRemoteRequestCode = Unique3<eqRemoteHost, eqRequest, eqResCode>;

using UniqueRemote_Success = Unique<eqRemoteHost, httpCodeIsSuccess>;
using UniqueRemoteUseridUseragent_Success = Unique3<eqRemoteHost, eqUserId, eqUserAgent, httpCodeIsSuccess>;



#endif // IG_FILTER_H
