#define ZIM_PRIVATE
#include "checks.h"
#include "../tools.h"
#include "../concurrent_cache.h"
#include "../metadata.h"

#include <cassert>
#include <map>
#include <unordered_map>
#include <list>
#include <sstream>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <queue>
#include <regex>
#include <unicode/utf8.h>
#include <zim/archive.h>
#include <zim/item.h>

namespace
{

std::unordered_map<LogTag, std::string> tagToStr = {
    {LogTag::ERROR,     "ERROR"},
    {LogTag::WARNING,   "WARNING"}
};

std::unordered_map<TestType, std::pair<LogTag, std::string>> errormapping = {
    { TestType::CHECKSUM,      {LogTag::ERROR, "Checksum"}},
    { TestType::INTEGRITY,     {LogTag::ERROR, "Integrity"}},
    { TestType::EMPTY,         {LogTag::ERROR, "Empty Article"}},
    { TestType::METADATA,      {LogTag::ERROR, "Metadata"}},
    { TestType::FAVICON,       {LogTag::ERROR, "Favicon"}},
    { TestType::MAIN_PAGE,     {LogTag::ERROR, "Main Page"}},
    { TestType::REDUNDANT,     {LogTag::WARNING, "Redundant Data"}},
    { TestType::URL_INTERNAL,  {LogTag::ERROR, "Internal URL"}},
    { TestType::URL_EXTERNAL,  {LogTag::ERROR, "External URL"}},
    { TestType::URL_EMPTY,     {LogTag::WARNING, "Empty link"}},
    { TestType::REDIRECT,      {LogTag::ERROR, "Redirect Loop"}},
    { TestType::MIME_TYPE,     {LogTag::WARNING, "MIME type"}},
    { TestType::HTML_ENCODING, {LogTag::ERROR, "HTML encoding"}},
};

struct MsgInfo
{
  TestType check;
  std::string msgTemplate;
};

std::unordered_map<MsgId, MsgInfo> msgTable = {
    { MsgId::CHECKSUM,         { TestType::CHECKSUM, "ZIM Archive Checksum in archive: {{&archive_checksum}}\n" } },
    { MsgId::MAIN_PAGE,        { TestType::MAIN_PAGE, "Main Page Index stored in Archive Header: {{&main_page_index}}" } },
    { MsgId::EMPTY_ENTRY,      { TestType::EMPTY, "Entry {{&path}} is empty" } },
    { MsgId::OUTOFBOUNDS_LINK, { TestType::URL_INTERNAL, "{{&link}} is out of bounds. Article: {{&path}}" } },
    { MsgId::ABSPATH_LINK,     { TestType::URL_INTERNAL, "{{&link}} is an absolute path link. Article: {{&path}}" } },
    { MsgId::DANGLING_LINKS,   { TestType::URL_INTERNAL, "Dangling link(s) in article '{{&path}}':\n{{#links}}  - '{{&value}}' (resolves to '{{&normalized_link}}')\n{{/links}}" } },
    { MsgId::EXTERNAL_LINK,    { TestType::URL_EXTERNAL, "{{&link}} is an external dependence in article {{&path}}" } },
    { MsgId::EMPTY_LINKS,      { TestType::URL_EMPTY, "Found {{&count}} empty links in article: {{&path}}" } },
    { MsgId::REDUNDANT_ITEMS,  { TestType::REDUNDANT, "{{&path1}} and {{&path2}}" } },
    { MsgId::METADATA,         { TestType::METADATA, "{{&error}}" } },
    { MsgId::REDIRECT_LOOP,    { TestType::REDIRECT, "Redirect loop exists from entry {{&entry_path}}\n"  } },
    { MsgId::MISSING_FAVICON,  { TestType::FAVICON, "Favicon is missing" } },
    { MsgId::MIME_TYPE_MISMATCH,
        { TestType::MIME_TYPE,
          "Entry {{&path}} has MIME type {{&mime_type}}, which is incompatible with the .{{&extension}} extension" } },
    { MsgId::MIME_TYPE_UNKNOWN,
        { TestType::MIME_TYPE,
          "Entry {{&path}} has undocumented MIME type {{&mime_type}} for the .{{&extension}} extension" } },
    { MsgId::HTML_ENCODING_DECLARATION, { TestType::HTML_ENCODING, "HTML article {{&path}} lacks a valid UTF-8 declaration" } },
    { MsgId::HTML_ENCODING_INVALID_UTF8, { TestType::HTML_ENCODING, "HTML article {{&path}} contains invalid UTF-8" } }
};

using kainjow::mustache::mustache;

template<typename T>
std::string toStr(T t)
{
  std::ostringstream ss;
  ss << t;
  return ss.str();
}

const char* toStr(TestType tt) {
  switch(tt) {
    case TestType::CHECKSUM:     return "checksum";
    case TestType::INTEGRITY:    return "integrity";
    case TestType::EMPTY:        return "empty";
    case TestType::METADATA:     return "metadata";
    case TestType::FAVICON:      return "favicon";
    case TestType::MAIN_PAGE:    return "main_page";
    case TestType::REDUNDANT:    return "redundant";
    case TestType::URL_INTERNAL: return "url_internal";
    case TestType::URL_EXTERNAL: return "url_external";
    case TestType::URL_EMPTY:    return "url_empty";
    case TestType::REDIRECT:     return "redirect";
    case TestType::MIME_TYPE:    return "mime_type";
    case TestType::HTML_ENCODING: return "html_encoding";
    default:  throw std::logic_error("Invalid TestType");
  };
}

typedef std::map<MsgParams::key_type, MsgParams::mapped_type> SortedMsgParams;
SortedMsgParams sortedMsgParams(const MsgParams& msgParams)
{
  return SortedMsgParams(msgParams.begin(), msgParams.end());
}

bool areAliases(const zim::Item& i1, const zim::Item& i2)
{
    return i1.getClusterIndex() == i2.getClusterIndex() && i1.getBlobIndex() == i2.getBlobIndex();
}

} // unnamed namespace

namespace JSON
{

OutputStream& operator<<(OutputStream& out, const kainjow::mustache::data& d)
{
  if (d.is_string()) {
    out << d.string_value();
  } else if (d.is_list()) {
    out << startArray;
    for ( const auto& el : d.list_value() ) {
      out << el;
    }
    out << endArray;
  } else if (d.is_object()) {
    // HACK: kainjow::mustache::data wrapping a kainjow::mustache::object
    // HACK: doesn't provide direct access to the object or its keys.
    // HACK: So assuming that an object is only used to wrap a string or a list
    // HACK: under a hardcoded key 'value'
    const auto* v = d.get("value");
    if ( v )
      out << *v;
  } else {
    out << "!!! UNSUPPORTED DATA TYPE !!!";
  }
  return out;
}

} // namespace JSON

JSON::OutputStream& operator<<(JSON::OutputStream& out, TestType check)
{
  return out << toStr(check);
}

JSON::OutputStream& operator<<(JSON::OutputStream& out, EnabledTests checks)
{
  out << JSON::startArray;
  for ( size_t i = 0; i < size_t(TestType::COUNT); ++i ) {
      if ( checks.isEnabled(TestType(i)) ) {
          out << TestType(i);
      }
  }
  out << JSON::endArray;
  return out;
}

ErrorLogger::ErrorLogger(bool _jsonOutputMode)
  : jsonOutputStream(_jsonOutputMode ? &std::cout : nullptr)
{
    testStatus.set();
    if (jsonOutputStream.enabled()) {
        jsonOutputStream << JSON::startObject;
    }
}

ErrorLogger::~ErrorLogger()
{
    if (logStreamOpen) {
        endLogStream();
    }
    if (jsonOutputStream.enabled()) {
        jsonOutputStream << JSON::endObject;
    }
}

void ErrorLogger::infoMsg(const std::string& msg) const {
  if ( !jsonOutputStream.enabled() ) {
    std::cout << msg << std::endl;
  }
}

void ErrorLogger::startLogStream() {
    if ( jsonOutputStream.enabled() && !logStreamOpen ) {
         jsonOutputStream << JSON::property("logs", JSON::startArray);
         logStreamOpen = true;
     }
}

void ErrorLogger::endLogStream() {
    if ( jsonOutputStream.enabled() && logStreamOpen ) {
         jsonOutputStream << JSON::endArray;
         logStreamOpen = false;
     }
}

void ErrorLogger::setTestResult(TestType type, bool status) {
    testStatus[size_t(type)] = status;
}

void ErrorLogger::addMsg(MsgId msgid, const MsgParams& msgParams)
{
  std::lock_guard<std::mutex> lock(this->msgMutex);
  const MsgInfo& m = msgTable.at(msgid);
    const auto tag = errormapping.at(m.check).first;
    if (tag == LogTag::ERROR) {
        setTestResult(m.check, false);
    }

  if (jsonOutputStream.enabled()) {
        jsonOutput({msgid, msgParams});
  } else {
        auto &p = errormapping.at(m.check);
    std::cout << "[" + tagToStr.at(tag) + "] " << p.second << ": "
                            << expand({msgid, msgParams}) << std::endl;
  }
}

std::string ErrorLogger::expand(const MsgIdWithParams& msg)
{
  const MsgInfo& m = msgTable.at(msg.msgId);
  mustache tmpl{m.msgTemplate};
  return tmpl.render(msg.msgParams);
}

void ErrorLogger::jsonOutput(const MsgIdWithParams& msg) const {
  const MsgInfo& m = msgTable.at(msg.msgId);
  jsonOutputStream << JSON::startObject;
  jsonOutputStream << JSON::property("check", m.check);
    jsonOutputStream << JSON::property(
            "level", tagToStr.at(errormapping.at(m.check).first));
  jsonOutputStream << JSON::property("message", expand(msg));

  for ( const auto& kv : sortedMsgParams(msg.msgParams) ) {
    jsonOutputStream << JSON::property(kv.first, kv.second);
  }
  jsonOutputStream << JSON::endObject;
}

bool ErrorLogger::overallStatus() const {
    for ( size_t i = 0; i < size_t(TestType::COUNT); ++i ) {
        if (errormapping.at(TestType(i)).first == LogTag::ERROR) {
            if ( testStatus[i] == false ) {
                return false;
            }
        }
    }
    return true;
}


void test_checksum(zim::Archive& archive, ErrorLogger& reporter) {
    reporter.infoMsg("[INFO] Verifying Internal Checksum...");
    bool result = archive.check();
    if (!result) {
        reporter.infoMsg("  [ERROR] Wrong Checksum in ZIM archive");
        reporter.addMsg(MsgId::CHECKSUM, {{"archive_checksum", archive.getChecksum()}});
    }
}

bool test_integrity(const std::string& filename, ErrorLogger& reporter) {
    reporter.infoMsg("[INFO] Verifying ZIM-archive structure integrity...");
    zim::IntegrityCheckList checks;
    checks.set(); // enable all checks (including checksum)
    bool result = zim::validate(filename, checks);
    reporter.setTestResult(TestType::INTEGRITY, result);
    if (!result) {
        reporter.infoMsg("  [ERROR] ZIM file's low level structure is invalid");
    }
    return result;
}


void test_metadata(const zim::Archive& archive, ErrorLogger& reporter) {
    reporter.infoMsg("[INFO] Checking metadata...");
    zim::Metadata metadata;
    for ( const auto& key : archive.getMetadataKeys() ) {
        const auto mi = archive.getMetadataItem(key);
        metadata.set(key, mi.getData(), mi.getMimetype());
    }
    for (const auto &error : metadata.check()) {
        reporter.addMsg(MsgId::METADATA, {{"error", error}});
    }
}

void test_favicon(const zim::Archive& archive, ErrorLogger& reporter) {
    reporter.infoMsg("[INFO] Searching for Favicon...");

    if ( archive.getIllustrationInfos(48, 48, 1).empty() )
      reporter.addMsg(MsgId::MISSING_FAVICON, {});
}

void test_mainpage(const zim::Archive& archive, ErrorLogger& reporter) {
    reporter.infoMsg("[INFO] Searching for main page...");
    bool testok = true;
    try {
      archive.getMainEntry();
    } catch(...) {
        testok = false;
    }
    if (!testok) {
        reporter.addMsg(MsgId::MAIN_PAGE, {{"main_page_index", toStr(archive.getMainEntryIndex())}});
    }
}


namespace {

// Scan the first 1024 bytes, ignoring comments and raw-text elements.
bool hasUtf8Declaration(const std::string& data)
{
    const auto prefix = asciitolower(data.substr(0, 1024));
    static const std::regex tag(
        R"re(<!--[\s\S]*?(?:-->|$)|<([a-z][a-z0-9:-]*)\b((?:[^>"']|"[^"]*"|'[^']*')*)>)re");
    static const std::regex attribute(
        R"re(([^\s"'<>/=]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'=<>]+)))?)re");
    static const std::regex contentCharset(
        R"re((?:^|;)\s*charset\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s;]+)))re");
    bool found = false;
    auto pos = prefix.cbegin();
    std::smatch match;
    while (std::regex_search(pos, prefix.cend(), match, tag)) {
        pos = match[0].second;
        const auto name = match[1].str();
        if (name == "body") break;
        if (name == "script" || name == "style" || name == "title" ||
            name == "textarea" || name == "template") {
            const auto close = prefix.find("</" + name, pos - prefix.cbegin());
            if (close == std::string::npos) break;
            const auto end = prefix.find('>', close);
            if (end == std::string::npos) break;
            pos = prefix.cbegin() + end + 1;
            continue;
        }
        if (name != "meta") continue;
        const auto attrs = match[2].str();
        std::map<std::string, std::string> values;
        for (auto i = std::sregex_iterator(attrs.begin(), attrs.end(), attribute);
             i != std::sregex_iterator(); ++i) {
            const auto& a = *i;
            values.emplace(a[1].str(), a[2].matched ? a[2].str() :
                           a[3].matched ? a[3].str() : a[4].str());
        }
        auto charset = values.find("charset");
        if (charset != values.end()) {
            if (charset->second != "utf-8") return false;
            found = true;
        } else if (values["http-equiv"] == "content-type") {
            std::smatch c;
            if (std::regex_search(values["content"], c, contentCharset)) {
                const auto value = c[1].matched ? c[1].str() :
                                   c[2].matched ? c[2].str() : c[3].str();
                if (value != "utf-8") return false;
                found = true;
            }
        }
    }
    return found;
}

bool isValidUtf8(const std::string& data)
{
    const auto* bytes = reinterpret_cast<const uint8_t*>(data.data());
    size_t offset = 0;
    while (offset < data.size()) {
        UChar32 codepoint;
        U8_NEXT(bytes, offset, data.size(), codepoint);
        if (codepoint < 0) return false;
    }
    return true;
}

} // unnamed namespace

void test_html_encoding(const std::string& path, const std::string& data,
                        ErrorLogger& reporter)
{
    if (!hasUtf8Declaration(data))
        reporter.addMsg(MsgId::HTML_ENCODING_DECLARATION, {{"path", path}});
    if (!isValidUtf8(data))
        reporter.addMsg(MsgId::HTML_ENCODING_INVALID_UTF8, {{"path", path}});
}

void test_mime_type(const std::string& path, const std::string& mimeType,
                    ErrorLogger& reporter)
{
    const auto extension = getFileExtension(path);
    if (!extension.empty() && isMimeTypeExtensionKnown(extension)) {
        if (!isMimeTypeKnown(mimeType)) {
            reporter.addMsg(MsgId::MIME_TYPE_UNKNOWN,
                            {{"path", path},
                             {"mime_type", mimeType},
                             {"extension", extension}});
        } else if (!isMimeTypeCompatibleWithExtension(extension, mimeType)) {
            reporter.addMsg(MsgId::MIME_TYPE_MISMATCH,
                            {{"path", path},
                             {"mime_type", mimeType},
                             {"extension", extension}});
        }
    }
}

namespace
{

class ArticleChecker
{
public: // types
    typedef std::vector<html_link> LinkCollection;

public: // functions
    ArticleChecker(const zim::Archive& _archive, ErrorLogger& _reporter, ProgressBar& _progress,
                   const ZimCheckOptions& _options)
        : archive(_archive)
        , reporter(_reporter)
        , progress(_progress)
        , options(_options)
        , linkStatusCache(64*1024)
    {
        progress.reset(archive.getEntryCount());
    }


    void check(zim::Entry entry);
    void detect_redundant_articles();

private: // types
    typedef std::vector<std::string> StringCollection;

    // collection of links grouped into sets of equivalent normalized links
    typedef std::map<std::string, StringCollection> GroupedLinkCollection;

private: // functions
    void check_mime_type(const zim::Item& item);
    void check_item(const zim::Item& item);
    void check_internal_links(zim::Item item, const LinkCollection& links);
    void check_internal_links(zim::Item item, const GroupedLinkCollection& groupedLinks);
    void check_external_links(zim::Item item, const LinkCollection& links);

    bool is_valid_internal_link(const std::string& link)
    {
      return linkStatusCache.getOrPut(link, [=](){
                return archive.hasEntryByPath(link);
      });
    }

private: // data
    const zim::Archive& archive;
    ErrorLogger& reporter;
    ProgressBar& progress;
    const ZimCheckOptions options;

    // All article with the same hash will be recorded in the same bucket of
    // this hash table.
    std::map<unsigned int, std::list<zim::entry_index_type>> hash_main;

    zim::ConcurrentCache<std::string, bool> linkStatusCache;
};

void ArticleChecker::check(zim::Entry entry)
{
    progress.report();

    const auto path = entry.getPath();
    const char ns = archive.hasNewNamespaceScheme() ? 'C' : path[0];

    if (entry.isRedirect() || ns == 'M') {
        return;
    }

    check_item(entry.getItem());
}

void ArticleChecker::check_item(const zim::Item& item)
{
    check_mime_type(item);

    if (item.getSize() == 0) {
        if (options.enabledTests.isEnabled(TestType::EMPTY)) {
            const auto path = item.getPath();
            const char ns = archive.hasNewNamespaceScheme() ? 'C' : path[0];
            if (ns == 'C' || ns=='A' || ns == 'I') {
                reporter.addMsg(MsgId::EMPTY_ENTRY, {{"path", path}});
            }
        }
        return;
    }

    const bool isHtml = cleanMimeType(item.getMimetype()) == "text/html";
    std::string data;
    if (options.enabledTests.isEnabled(TestType::REDUNDANT) || isHtml)
        data = item.getData();

    if(options.enabledTests.isEnabled(TestType::REDUNDANT))
        hash_main[adler32(data)].push_back( item.getIndex() );

    if (!isHtml)
        return;

    if (options.enabledTests.isEnabled(TestType::HTML_ENCODING))
        test_html_encoding(item.getPath(), data, reporter);

    ArticleChecker::LinkCollection links;
    if (options.enabledTests.isEnabled(TestType::URL_INTERNAL) ||
        options.enabledTests.isEnabled(TestType::URL_EXTERNAL)) {
        links = generic_getLinks(data);
    }

    if(options.enabledTests.isEnabled(TestType::URL_INTERNAL))
    {
        check_internal_links(item, links);
    }

    if (options.enabledTests.isEnabled(TestType::URL_EXTERNAL))
    {
        check_external_links(item, links);
    }
}

void ArticleChecker::check_mime_type(const zim::Item& item)
{
    if (options.enabledTests.isEnabled(TestType::MIME_TYPE)) {
        test_mime_type(item.getPath(), item.getMimetype(), reporter);
    }
}

void ArticleChecker::check_internal_links(zim::Item item, const LinkCollection& links)
{
    const auto path = item.getPath();
    InternalLinkResolver linkResolver(path);

    ArticleChecker::GroupedLinkCollection groupedLinks;
    int nremptylinks = 0;
    for (const auto &l : links)
    {
        if (l.link.empty())
        {
            nremptylinks++;
            continue;
        }
        if (l.link.front() == '#' || l.link.front() == '?') continue;
        if (l.isInternalUrl() == false) continue;


        std::string resolved;
        try {
            resolved = linkResolver.resolveLinkTarget(l.link);
        } catch ( const AbsolutePathURL& ) {
            reporter.addMsg(MsgId::ABSPATH_LINK, {{"link", l.link}, {"path", path}});
            continue;
        } catch ( const OutOfBoundsURL& ) {
            reporter.addMsg(MsgId::OUTOFBOUNDS_LINK, {{"link", l.link}, {"path", path}});
            continue;
        }

        groupedLinks[resolved].push_back(l.link);
    }

    if (nremptylinks)
    {
        reporter.addMsg(MsgId::EMPTY_LINKS, {{"count", toStr(nremptylinks)}, {"path", path}});
    }

    check_internal_links(item, groupedLinks);
}

void ArticleChecker::check_internal_links(zim::Item item, const GroupedLinkCollection& groupedLinks)
{
    const auto path = item.getPath();
    for(const auto &p: groupedLinks)
    {
        const std::string link = p.first;
        if (!is_valid_internal_link(link)) {
            kainjow::mustache::list links;
            for (const auto &olink : p.second)
                links.push_back({"value", olink});
            reporter.addMsg(MsgId::DANGLING_LINKS, {{"path", path}, {"normalized_link", link}, {"links", links}});
            if (options.quick)
                break;
        }
    }
}

void ArticleChecker::check_external_links(zim::Item item, const LinkCollection& links)
{
    const auto path = item.getPath();
    for (const auto &l: links)
    {
        if (l.attribute == html_link::SRC && l.isExternalUrl())
        {
            reporter.addMsg(MsgId::EXTERNAL_LINK, {{"link", l.link}, {"path", path}});
            if (options.quick)
                break;
        }
    }
}

void ArticleChecker::detect_redundant_articles()
{
    reporter.infoMsg("[INFO] Searching for redundant articles...");
    reporter.infoMsg("  Verifying Similar Articles for redundancies...");
    std::ostringstream output_details;
    progress.reset(hash_main.size());
    for(const auto &it: hash_main)
    {
        progress.report();
        auto l = it.second;
        while ( !l.empty() ) {
            // The way we have constructed `l`, e1 MUST BE an item
            const auto e1 = archive.getEntryByPath(l.front()).getItem();
            l.pop_front();
            if ( !l.empty() ) {
                std::unique_ptr<std::string> s1;
                decltype(l) articlesDifferentFromE1;
                for(auto other : l) {
                    // The way we have constructed `l`, e2 MUST BE an item
                    const auto e2 = archive.getEntryByPath(other).getItem();
                    if (areAliases(e1, e2)) {
                        continue;
                    }
                    if (!s1) {
                        s1 = std::make_unique<std::string>(e1.getData());
                    }
                    std::string s2 = e2.getData();
                    if (*s1 != s2 ) {
                        articlesDifferentFromE1.push_back(other);
                        continue;
                    }

                    reporter.addMsg(MsgId::REDUNDANT_ITEMS, {{"path1", e1.getPath()}, {"path2", e2.getPath()}});
                }
                l.swap(articlesDifferentFromE1);
            }
        }
    }
}

class TaskStream
{
public: // constants
    const static size_t MAX_SIZE = 1000;

public: // functions
    explicit TaskStream(ArticleChecker* ac)
        : articleChecker(*ac)
        , expectingMoreTasks(true)
    {
        thread = std::thread([this]() { this->processTasks(); });
    }

    ~TaskStream()
    {
        finish();
    }

    // Wait for all tasks to complete and terminate the worker thread.
    // The TaskStream object becomes unusable after call to finish().
    void finish()
    {
        noMoreTasks();
        if ( thread.joinable()) {
          thread.join();
        }
    }

    void addTask(zim::Entry entry)
    {
        assert(expectingMoreTasks);
        std::unique_lock<std::mutex> lock(mutex);

        while ( inIsBlocked() )
            waitUntilInIsUnblocked(lock);

        taskQueue.push(entry);
        unblockOut();
    }

    void noMoreTasks()
    {
        std::lock_guard<std::mutex> lock(mutex);
        expectingMoreTasks = false;
        unblockOut();
    }

private: // types
    typedef std::shared_ptr<zim::Entry> Task;

private: // functions
    void processTasks()
    {
        while ( true )
        {
            const auto t = getNextTask();
            if ( !t )
                break;
            articleChecker.check(*t);
        }
    }

    bool inIsBlocked() const
    {
        return taskQueue.size() >= MAX_SIZE;
    }

    bool outIsBlocked() const
    {
        return expectingMoreTasks && taskQueue.empty();
    }

    void waitUntilInIsUnblocked(std::unique_lock<std::mutex>& lock)
    {
        cv.wait(lock);
    }

    void waitUntilOutIsUnblocked(std::unique_lock<std::mutex>& lock)
    {
        cv.wait(lock);
    }

    void unblockIn()
    {
        cv.notify_one();
    }

    void unblockOut()
    {
        cv.notify_one();
    }

    Task getNextTask()
    {
        std::unique_lock<std::mutex> lock(mutex);
        if ( outIsBlocked() )
            waitUntilOutIsUnblocked(lock);

        Task t;
        if ( !taskQueue.empty() )
        {
            t = std::make_shared<zim::Entry>(taskQueue.front());
            taskQueue.pop();
            unblockIn();
        }
        return t;
    }

private: // data
    ArticleChecker& articleChecker;
    std::queue<zim::Entry> taskQueue;
    std::mutex mutex;
    std::thread thread;

    // cv is used for managing the blocking & unblocking of both ends of the
    // task queue. This is possible with a single std::condition_variable due
    // to the fact that both ends of the queue cannot be blocked at the same
    // time:
    // 1. when the input is blocked (because the queue is full), the consumer
    //    is free to proceed (thus unblocking the input).
    // 2. when the output is blocked (becuase the queue is empty while more data
    //    has been promised) the producer is welcome to use the input end.
    // Thus only the consumer or the producer waits on cv.
    std::condition_variable cv;

    std::atomic<bool> expectingMoreTasks;
};


zim::cluster_index_type getClusterIndexOfZimEntry(zim::Entry e)
{
    return e.isRedirect() ? 0 : e.getItem().getClusterIndex();
}

class TaskDispatcher
{
public: // functions
    explicit TaskDispatcher(ArticleChecker* ac, unsigned n)
        : currentCluster(-1)
    {
        while ( n-- )
            taskStreams.emplace_back(ac);
    }

    void addTask(zim::Entry entry)
    {
        // Assuming that the entries are passed in in cluster order
        // (which is currently the case for zim::Archive::iterEfficient())
        const auto entryCluster = getClusterIndexOfZimEntry(entry);
        if ( currentCluster != entryCluster )
        {
            taskStreams.splice(taskStreams.end(), taskStreams, taskStreams.begin());
            currentCluster = entryCluster;
        }
        taskStreams.begin()->addTask(entry);
    }

    // Wait for all tasks to complete and terminate the worker threads.
    // The TaskDispatcher object becomes unusable after call to finish().
    void finish()
    {
        taskStreams.clear();
    }

private: // data
    std::list<TaskStream> taskStreams;
    zim::cluster_index_type currentCluster;
};

} // unnamed namespace

void test_articles(const zim::Archive& archive, ErrorLogger& reporter, ProgressBar& progress,
                   const ZimCheckOptions& options, int thread_count) {
    ArticleChecker articleChecker(archive, reporter, progress, options);
    reporter.infoMsg("[INFO] Verifying Articles' content...");

    TaskDispatcher td(&articleChecker, thread_count);
    for (auto& entry:archive.iterEfficient()) {
        td.addTask(entry);
    }
    td.finish();

    if (options.enabledTests.isEnabled(TestType::REDUNDANT))
    {
        articleChecker.detect_redundant_articles();
    }
}

namespace
{

class RedirectionTable
{
private: // types
    enum LoopStatus : uint8_t
    {
        UNKNOWN,
        LOOP,
        NONLOOP
    };

public: // functions
    explicit RedirectionTable(size_t entryCount)
    {
        loopStatus.reserve(entryCount);
        redirTable.reserve(entryCount);
    }

    void addRedirectionEntry(zim::entry_index_type targetEntryIndex)
    {
        redirTable.push_back(targetEntryIndex);
        loopStatus.push_back(LoopStatus::UNKNOWN);
    }

    void addItem()
    {
        redirTable.push_back(redirTable.size());
        loopStatus.push_back(LoopStatus::NONLOOP);
    }

    size_t size() const { return redirTable.size(); }

    bool isInRedirectionLoop(zim::entry_index_type i)
    {
        if ( loopStatus[i] == UNKNOWN )
        {
            resolveLoopStatus(i);
        }

        return loopStatus[i] == LOOP;
    }

private: // functions
    LoopStatus detectLoopStatus(zim::entry_index_type i) const
    {
        auto i1 = i;
        auto i2 = i;
        // Follow redirections until an entry with known loop status
        // is found.
        // i2 moves through redirections at twice the speed of i1
        // if i2 runs over i1 then they are both inside a redirection loop
        for (bool moveI1 = false ; ; moveI1 = !moveI1)
        {
            if ( loopStatus[i2] != LoopStatus::UNKNOWN )
                return loopStatus[i2];

            i2 = redirTable[i2];

            if ( i2 == i1 )
                return LoopStatus::LOOP;

            if ( moveI1 )
                i1 = redirTable[i1];
        }
    }

    void resolveLoopStatus(zim::entry_index_type i)
    {
        const LoopStatus s = detectLoopStatus(i);
        for ( ; loopStatus[i] == LoopStatus::UNKNOWN; i = redirTable[i] )
        {
            loopStatus[i] = s;
        }
    }

private: // data
    std::vector<zim::entry_index_type> redirTable;
    std::vector<LoopStatus> loopStatus;
};

} // unnamed namespace

void test_redirect_loop(const zim::Archive& archive, ErrorLogger& reporter) {
    reporter.infoMsg("[INFO] Checking for redirect loops...");

    RedirectionTable redirTable(archive.getAllEntryCount());
    for(const auto& entry: archive.iterByPath())
    {
        if ( entry.isRedirect() )
            redirTable.addRedirectionEntry(entry.getRedirectEntryIndex());
        else
            redirTable.addItem();
    }

    for(zim::entry_index_type i = 0; i < redirTable.size(); ++i )
    {
        if(redirTable.isInRedirectionLoop(i)){
            const auto entry = archive.getEntryByPath(i);
            reporter.addMsg(MsgId::REDIRECT_LOOP, {{"entry_path", entry.getPath()}});
        }
    }
}
