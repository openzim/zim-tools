#include <sstream>

#include "gtest/gtest.h"

#include "zim/zim.h"
#include "zim/archive.h"
#include "../src/zimcheck/checks.h"
#include "testing_helpers.h"

std::string getLine(std::string str) {
  std::istringstream f(str);
  std::string line;
  std::getline(f, line);
  return line;
}

TEST(zimfilechecks, test_checksum)
{
    std::string fn = "data/zimfiles/wikibooks_be_all_nopic_2017-02.zim";

    zim::Archive archive(fn);
    ErrorLogger logger;

    test_checksum(archive, logger);

    ASSERT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, test_metadata)
{
    std::string fn = "data/zimfiles/good.zim";

    zim::Archive archive(fn);
    ErrorLogger logger;

    test_metadata(archive, logger);

    ASSERT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, test_favicon)
{
    std::string fn = "data/zimfiles/wikibooks_be_all_nopic_2017-02.zim";

    zim::Archive archive(fn);
    ErrorLogger logger;

    test_favicon(archive, logger);

    ASSERT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, test_mainpage)
{
    std::string fn = "data/zimfiles/wikibooks_be_all_nopic_2017-02.zim";

    zim::Archive archive(fn);
    ErrorLogger logger;

    test_mainpage(archive, logger);

    ASSERT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, test_articles)
{
    std::string fn = "data/zimfiles/wikibooks_be_all_nopic_2017-02.zim";

    zim::Archive archive(fn);
    ErrorLogger logger;
    ProgressBar progress(1);
    EnabledTests all_checks; all_checks.enableAll();
    ZimCheckOptions options;
    options.enabledTests = all_checks;
    test_articles(archive, logger, progress, options);

    ASSERT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, test_redirect_loop_pass)
{
  std::string fn = "data/zimfiles/wikibooks_be_all_nopic_2017-02.zim";

  zim::Archive archive(fn);
  ErrorLogger logger;

  test_redirect_loop(archive, logger);

  ASSERT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, test_redirect_loop_fail)
{
  ErrorLogger logger;
  std::string poor_zim = "data/zimfiles/poor.zim";
  zim::Archive archive_poor(poor_zim);
  test_redirect_loop(archive_poor, logger);
  ASSERT_FALSE(logger.overallStatus());
}

TEST(zimfilechecks, warning_does_not_fail_check)
{
  CapturedStdout output;
  ErrorLogger logger;

  logger.addMsg(MsgId::EMPTY_LINKS, {{"count", "1"}, {"path", "article.html"}});

  EXPECT_EQ(std::string(output),
            "[WARNING] Empty link: Found 1 empty links in article: article.html\n");
  EXPECT_TRUE(logger.overallStatus());
}

int zimcheck (const std::vector<const char*>& args);

const std::string zimcheck_help_message(
R"(Zimcheck checks the quality of a ZIM file.

Usage:
  zimcheck [options] [ZIMFILE]

Options:
 -A --all             run all tests. Default if no flags are given.
 -0 --empty           Empty content
 -C --checksum        Internal CheckSum Test
 -I --integrity       Low-level correctness/integrity checks
 -M --metadata        MetaData Entries
 -F --favicon         Favicon
 -P --main            Main page
 -R --redundant       Redundant data check
 -U --url_internal    URL check - Internal URLs
 -X --url_external    URL check - External URLs
 -Q --quick           Report at most one error of each type per ZIM entry
 -B --progress        Print progress report
 -J --json            Output in JSON format
 -H --help            Displays Help
 -V --version         Displays software version
 -L --redirect_loop   Checks for the existence of redirect loops
 -T --mime_type       Filename extension and MIME type coherence
 -E --html_encoding   HTML UTF-8 encoding and declaration
 -W=<nb_thread> --threads=<nb_thread>  count of threads to utilize [default: 1]

Examples:
 zimcheck -A wikipedia.zim
 zimcheck --checksum --redundant wikipedia.zim
 zimcheck -F -R wikipedia.zim
 zimcheck -M --favicon wikipedia.zim
)");

TEST(zimcheck, help)
{
    {
      CapturedStdout zimcheck_output;
      ASSERT_EQ(-1, zimcheck({"zimcheck", "-H"}));
      ASSERT_EQ(zimcheck_help_message, std::string(zimcheck_output));
    }
    {
      CapturedStdout zimcheck_output;
      ASSERT_EQ(-1, zimcheck({"zimcheck", "--help"}));
      ASSERT_EQ(zimcheck_help_message, std::string(zimcheck_output));
    }
}

TEST(zimcheck, version)
{
    std::string version = "zim-tools " + std::string(VERSION);

    {
      CapturedStdout zimcheck_output;
      ASSERT_EQ(0, zimcheck({"zimcheck", "-V"}));
      ASSERT_EQ(version, getLine(std::string(zimcheck_output)));
    }
    {
      CapturedStdout zimcheck_output;
      ASSERT_EQ(0, zimcheck({"zimcheck", "--version"}));
      ASSERT_EQ(version, getLine(std::string(zimcheck_output)));
    }
}

TEST(zimcheck, nozimfile)
{
    const std::string expected_stderr = "No file provided as argument\n";
    {
      CapturedStdout zimcheck_output;
      CapturedStderr zimcheck_stderr;
      ASSERT_EQ(-1, zimcheck({"zimcheck"}));
      ASSERT_EQ(expected_stderr, std::string(zimcheck_stderr));
      ASSERT_EQ(zimcheck_help_message, std::string(zimcheck_output));
    }
}

const char GOOD_ZIMFILE[] = "data/zimfiles/good.zim";
const char POOR_ZIMFILE[] = "data/zimfiles/poor.zim";
const char BAD_CHECKSUM_ZIMFILE[] = "data/zimfiles/bad_checksum.zim";

using CmdLineImpl = std::vector<const char*>;
struct CmdLine : CmdLineImpl {
  CmdLine(const std::initializer_list<value_type>& il)
    : CmdLineImpl(il)
  {}
};

std::ostream& operator<<(std::ostream& out, const CmdLine& c)
{
  out << "Test context:\n";
  for ( const auto& a : c )
    out << " " << a;
  out << std::endl;
  return out;
}

const char EMPTY_STDERR[] = "";

void test_zimcheck_single_option(std::vector<const char*> optionAliases,
                                 const char* zimfile,
                                 int expected_exit_code,
                                 const std::string& expected_stdout,
                                 const std::string& expected_stderr)
{
    for ( const char* opt : optionAliases )
    {
        CapturedStdout zimcheck_output;
        CapturedStderr zimcheck_stderr;
        const CmdLine cmdline{"zimcheck", opt, zimfile};
        EXPECT_EQ(expected_exit_code, zimcheck(cmdline)) << cmdline;
        EXPECT_EQ(expected_stderr, std::string(zimcheck_stderr)) << cmdline;
        EXPECT_EQ(expected_stdout, std::string(zimcheck_output)) << cmdline;
    }
}

TEST(zimcheck, integrity_goodzimfile)
{
    const std::string expected_output(
        "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
        "[INFO] Zimcheck version is " VERSION "\n"
        "[INFO] Verifying ZIM-archive structure integrity..." "\n"
        "[INFO] Overall Test Status: Pass" "\n"
        "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-I", "--integrity"},
        GOOD_ZIMFILE,
        0,
        expected_output,
        EMPTY_STDERR
    );
}

TEST(zimcheck, checksum_goodzimfile)
{
    const std::string expected_output(
        "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
        "[INFO] Zimcheck version is " VERSION "\n"
        "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
        "[INFO] Verifying Internal Checksum..." "\n"
        "[INFO] Overall Test Status: Pass" "\n"
        "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-C", "--checksum"},
        GOOD_ZIMFILE,
        0,
        expected_output,
        EMPTY_STDERR
    );
}

TEST(zimcheck, metadata_goodzimfile)
{
    const std::string expected_output(
        "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
        "[INFO] Zimcheck version is " VERSION "\n"
        "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
        "[INFO] Checking metadata..." "\n"
        "[INFO] Overall Test Status: Pass" "\n"
        "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-M", "--metadata"},
        GOOD_ZIMFILE,
        0,
        expected_output,
        EMPTY_STDERR
    );
}

TEST(zimcheck, favicon_goodzimfile)
{
    const std::string expected_output(
        "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
        "[INFO] Zimcheck version is " VERSION "\n"
        "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
        "[INFO] Searching for Favicon..." "\n"
        "[INFO] Overall Test Status: Pass" "\n"
        "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-F", "--favicon"},
        GOOD_ZIMFILE,
        0,
        expected_output,
        EMPTY_STDERR
    );
}

TEST(zimcheck, mainpage_goodzimfile)
{
    const std::string expected_output(
        "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
        "[INFO] Zimcheck version is " VERSION "\n"
        "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
        "[INFO] Searching for main page..." "\n"
        "[INFO] Overall Test Status: Pass" "\n"
        "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-P", "--main"},
        GOOD_ZIMFILE,
        0,
        expected_output,
        EMPTY_STDERR
    );
}

TEST(zimcheck, article_content_goodzimfile)
{
    const std::string expected_output(
        "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
        "[INFO] Zimcheck version is " VERSION "\n"
        "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
        "[INFO] Verifying Articles' content..." "\n"
        "[INFO] Overall Test Status: Pass" "\n"
        "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {
          "-0", "--empty",              // Any of these options triggers
          "-U", "--url_internal", // checking of the article contents.
          "-X", "--url_external"  // For a good ZIM file there is no
        },                              // difference in the output.
        GOOD_ZIMFILE,
        0,
        expected_output,
        EMPTY_STDERR
    );
}

TEST(zimcheck, redundant_articles_goodzimfile)
{
    const std::string expected_output(
        "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
        "[INFO] Zimcheck version is " VERSION "\n"
        "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
        "[INFO] Verifying Articles' content..." "\n"
        "[INFO] Searching for redundant articles..." "\n"
        "  Verifying Similar Articles for redundancies..." "\n"
        "[INFO] Overall Test Status: Pass" "\n"
        "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-R", "--redundant"},
        GOOD_ZIMFILE,
        0,
        expected_output,
        EMPTY_STDERR
    );
}

TEST(zimcheck, redirect_loop_goodzimfile)
{
  const std::string expected_output(
    "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
    "[INFO] Zimcheck version is " VERSION "\n"
    "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
    "[INFO] Checking for redirect loops..." "\n"
    "[INFO] Overall Test Status: Pass" "\n"
    "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
  );

  test_zimcheck_single_option(
    {"-L", "--redirect_loop"},
    GOOD_ZIMFILE,
    0,
    expected_output,
    EMPTY_STDERR
  );
}

TEST(zimcheck, mime_type_goodzimfile)
{
    const std::string expected_output(
      "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[INFO] Overall Test Status: Pass" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
      {"-T", "--mime_type"},
      GOOD_ZIMFILE,
      0,
      expected_output,
      EMPTY_STDERR
    );
}

TEST(zimfilechecks, mime_type_compatible)
{
    CapturedStdout output;
    ErrorLogger logger;

    test_mime_type("photo.JPEG", "IMAGE/JPEG", logger);
    test_mime_type("index.html", "text/html;charset=utf-8", logger);
    test_mime_type("script.js", "text/javascript", logger);
    test_mime_type("legacy.js", "application/javascript", logger);
    test_mime_type("feed.xml", "application/xml", logger);
    test_mime_type("legacy.xml", "text/xml", logger);
    test_mime_type("sound.ogg", "application/ogg", logger);
    test_mime_type("audio.ogg", "audio/ogg", logger);
    test_mime_type("video.ogg", "video/ogg", logger);
    test_mime_type("slides.odp", "application/vnd.oasis.opendocument.presentation", logger);
    test_mime_type("README", "text/plain", logger);
    test_mime_type(".jpg", "image/png", logger);
    EXPECT_TRUE(std::string(output).empty());
    EXPECT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, mime_type_mismatch)
{
    CapturedStdout output;
    ErrorLogger logger;

    test_mime_type("photo.jpg", "image/png", logger);

    EXPECT_EQ(std::string(output),
          "[WARNING] MIME type: Entry photo.jpg has MIME type image/png, "
          "which is incompatible with the .jpg extension\n");
    EXPECT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, mime_type_json_mismatch)
{
    CapturedStdout output;
    {
        ErrorLogger logger(true);
        logger.startLogStream();
        test_mime_type("photo.jpg", "image/png", logger);
        logger.endLogStream();
    }

    EXPECT_EQ(std::string(output),
        "{"                                                               "\n"
        "  \"logs\" : ["                                                 "\n"
        "    {"                                                           "\n"
        "      \"check\" : \"mime_type\","                              "\n"
        "      \"level\" : \"WARNING\","                                "\n"
        "      \"message\" : \"Entry photo.jpg has MIME type image/png, which is incompatible with the .jpg extension\"," "\n"
        "      \"extension\" : \"jpg\","                                 "\n"
        "      \"mime_type\" : \"image/png\","                           "\n"
        "      \"path\" : \"photo.jpg\""                                 "\n"
        "    }"                                                           "\n"
        "  ]"                                                             "\n"
        "}"                                                               "\n"
      );
}

TEST(zimfilechecks, mime_type_unknown_extension_is_skipped)
{
  CapturedStdout output;
  ErrorLogger logger;

  test_mime_type("data.unknown", "application/octet-stream", logger);

  EXPECT_TRUE(std::string(output).empty());
  EXPECT_TRUE(logger.overallStatus());
}

TEST(zimfilechecks, mime_type_unknown_mime_is_warning)
{
  CapturedStdout output;
  ErrorLogger logger;

  test_mime_type("data.jpg", "application/octet-stream", logger);

  EXPECT_EQ(std::string(output),
      "[WARNING] MIME type: Entry data.jpg has undocumented MIME type "
      "application/octet-stream for the .jpg extension\n");
  EXPECT_TRUE(logger.overallStatus());
}

const std::string ALL_CHECKS_OUTPUT_ON_GOODZIMFILE(
      "[INFO] Checking zim file data/zimfiles/good.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[INFO] Verifying ZIM-archive structure integrity..." "\n"
      "[INFO] Avoiding redundant checksum test (already performed by the integrity check)." "\n"
      "[INFO] Checking metadata..." "\n"
      "[INFO] Searching for Favicon..." "\n"
      "[INFO] Searching for main page..." "\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[INFO] Searching for redundant articles..." "\n"
      "  Verifying Similar Articles for redundancies..." "\n"
      "[INFO] Checking for redirect loops..." "\n"
      "[INFO] Overall Test Status: Pass" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
);

TEST(zimcheck, nooptions_goodzimfile)
{
    CapturedStdout zimcheck_output;
    ASSERT_EQ(0, zimcheck({"zimcheck", GOOD_ZIMFILE}));

    ASSERT_EQ(ALL_CHECKS_OUTPUT_ON_GOODZIMFILE, std::string(zimcheck_output));
}

TEST(zimcheck, all_checks_goodzimfile)
{
    test_zimcheck_single_option(
        {"-A", "--all"},
        GOOD_ZIMFILE,
        0,
        ALL_CHECKS_OUTPUT_ON_GOODZIMFILE,
        EMPTY_STDERR
    );
}

TEST(zimcheck, invalid_option)
{
    {
      CapturedStdout zimcheck_output;
      CapturedStderr zimcheck_stderr;
      ASSERT_EQ(1, zimcheck({"zimcheck", "-Z", GOOD_ZIMFILE}));
      ASSERT_EQ("Unexpected argument: -Z, data/zimfiles/good.zim\n", std::string(zimcheck_stderr));
      ASSERT_EQ(zimcheck_help_message, std::string(zimcheck_output));
    }
}

TEST(zimcheck, invalid_long_option)
{
    {
      CapturedStdout zimcheck_output;
      CapturedStderr zimcheck_stderr;
      ASSERT_EQ(1, zimcheck({"zimcheck", "--oops", GOOD_ZIMFILE}));
      ASSERT_EQ("Unexpected argument: --oops, data/zimfiles/good.zim\n", std::string(zimcheck_stderr));
      ASSERT_EQ(zimcheck_help_message, std::string(zimcheck_output));
    }
}

TEST(zimcheck, json_goodzimfile)
{
    CapturedStdout zimcheck_output;
    ASSERT_EQ(0, zimcheck({
      "zimcheck",
      "--json",
      "data/zimfiles/good.zim"
    }));

    ASSERT_EQ(
      "{"                                                           "\n"
      "  \"zimcheck_version\" : \"" VERSION "\","                   "\n"
      "  \"checks\" : ["                                            "\n"
      "    \"checksum\","                                           "\n"
      "    \"integrity\","                                          "\n"
      "    \"empty\","                                              "\n"
      "    \"metadata\","                                           "\n"
      "    \"favicon\","                                            "\n"
      "    \"main_page\","                                          "\n"
      "    \"redundant\","                                          "\n"
      "    \"url_internal\","                                       "\n"
      "    \"url_external\","                                       "\n"
      "    \"url_empty\","                                          "\n"
      "    \"redirect\","                                           "\n"
      "    \"mime_type\""                                           "\n"
      "  ],"                                                        "\n"
      "  \"file_name\" : \"data/zimfiles/good.zim\","               "\n"
      "  \"file_uuid\" : \"00000000-0000-0000-0000-000000000000\"," "\n"
      "  \"logs\" : ["                                              "\n"
      "  ],"                                                        "\n"
      "  \"status\" : true"                                         "\n"
      "}" "\n"
      , std::string(zimcheck_output)
    );
}

TEST(zimcheck, bad_checksum)
{
    const std::string expected_output(
      "[INFO] Checking zim file data/zimfiles/bad_checksum.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
      "[INFO] Verifying Internal Checksum..." "\n"
      "  [ERROR] Wrong Checksum in ZIM archive" "\n"
      "[ERROR] Checksum: ZIM Archive Checksum in archive: 00000000000000000000000000000000" "\n"
      "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-C", "--checksum"},
        BAD_CHECKSUM_ZIMFILE,
        1,
        expected_output,
        EMPTY_STDERR
    );
}

TEST(zimcheck, metadata_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
      "[INFO] Checking metadata..." "\n"
      "[ERROR] Metadata: Missing mandatory metadata: Title" "\n"
      "[ERROR] Metadata: Missing mandatory metadata: Description" "\n"
      "[ERROR] Metadata: Missing mandatory metadata: Illustration_48x48@1" "\n"
      "[ERROR] Metadata: Language must contain at least 3 characters" "\n"
      "[ERROR] Metadata: Language doesn't match regex: ^\\w{3}(,\\w{3})*$" "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-M", "--metadata"},
        POOR_ZIMFILE,
        1,
        expected_stdout,
        EMPTY_STDERR
    );
}

TEST(zimcheck, favicon_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
      "[INFO] Searching for Favicon..." "\n"
      "[ERROR] Favicon: Favicon is missing" "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-F", "--favicon"},
        POOR_ZIMFILE,
        1,
        expected_stdout,
        EMPTY_STDERR
    );
}

TEST(zimcheck, mainpage_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
      "[INFO] Searching for main page..." "\n"
      "[ERROR] Main Page: Main Page Index stored in Archive Header: 4294967295" "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-P", "--main"},
        POOR_ZIMFILE,
        1,
        expected_stdout,
        EMPTY_STDERR
    );
}

TEST(zimcheck, empty_items_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[ERROR] Empty Article: Entry empty.html is empty" "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-0", "--empty"},
        POOR_ZIMFILE,
        1,
        expected_stdout,
        EMPTY_STDERR
    );
}

TEST(zimcheck, internal_url_check_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data." "\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[ERROR] Internal URL: /A/article1.html is an absolute path link. Article: abspath_link.html" "\n"
      "[ERROR] Internal URL: Dangling link(s) in article 'dangling_link.html':" "\n"
      "  - 'A/non_existent.html' (resolves to 'A/non_existent.html')" "\n"
      "\n"
      "[ERROR] Internal URL: Dangling link(s) in article 'dangling_link.html':" "\n"
      "  - 'A/removed.html' (resolves to 'A/removed.html')" "\n"
      "\n"
      "[WARNING] Empty link: Found 1 empty links in article: empty_link.html" "\n"
      "[ERROR] Internal URL: ../../oops.html is out of bounds. Article: outofbounds_link.html" "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-U", "--url_internal"},
        POOR_ZIMFILE,
        1,
        expected_stdout,
        EMPTY_STDERR
    );
}

TEST(zimcheck, external_url_check_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data." "\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[ERROR] External URL: http://a.io/pic.png is an external dependence in article external_image_http.html" "\n"
      "[ERROR] External URL: https://a.io/pic.png is an external dependence in article external_image_https.html" "\n"
      "[ERROR] External URL: //a.io/pic.png is an external dependence in article external_image_protocol_relative.html" "\n"
      "[ERROR] External URL: http://a.io/img.png is an external dependence in article multi_external_src.html" "\n"
      "[ERROR] External URL: http://example.com/ is an external dependence in article multi_external_src.html" "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-X", "--url_external"},
        POOR_ZIMFILE,
        1,
        expected_stdout,
        EMPTY_STDERR
    );
}

TEST(zimcheck, quick_internal_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data." "\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[ERROR] Internal URL: /A/article1.html is an absolute path link. Article: abspath_link.html" "\n"
      "[ERROR] Internal URL: Dangling link(s) in article 'dangling_link.html':" "\n"
      "  - 'A/non_existent.html' (resolves to 'A/non_existent.html')" "\n"
      "\n"
      "[WARNING] Empty link: Found 1 empty links in article: empty_link.html" "\n"
      "[ERROR] Internal URL: ../../oops.html is out of bounds. Article: outofbounds_link.html" "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    for (const char* quick_flag : {"--quick", "-Q"})
    {
        CapturedStdout zimcheck_output;
        ASSERT_EQ(1, zimcheck({"zimcheck", "-U", quick_flag, POOR_ZIMFILE}));
        ASSERT_EQ(expected_stdout, std::string(zimcheck_output));
    }
}

TEST(zimcheck, quick_external_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data." "\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[ERROR] External URL: http://a.io/pic.png is an external dependence in article external_image_http.html" "\n"
      "[ERROR] External URL: https://a.io/pic.png is an external dependence in article external_image_https.html" "\n"
      "[ERROR] External URL: //a.io/pic.png is an external dependence in article external_image_protocol_relative.html" "\n"
      "[ERROR] External URL: http://a.io/img.png is an external dependence in article multi_external_src.html" "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    for (const char* quick_flag : {"--quick", "-Q"})
    {
        CapturedStdout zimcheck_output;
        ASSERT_EQ(1, zimcheck({"zimcheck", "-X", quick_flag, POOR_ZIMFILE}));
        ASSERT_EQ(expected_stdout, std::string(zimcheck_output));
    }
}

TEST(zimcheck, quick_json)
{
    const std::string expected_json(
      "{"                                                                   "\n"
      "  \"zimcheck_version\" : \"" VERSION "\","                           "\n"
      "  \"checks\" : ["                                                    "\n"
      "    \"url_internal\""                                                "\n"
      "  ],"                                                                "\n"
      "  \"quick\" : true,"                                                 "\n"
      "  \"file_name\" : \"data/zimfiles/poor.zim\","                       "\n"
      "  \"file_uuid\" : \"00000000-0000-0000-0000-000000000000\","         "\n"
      "  \"logs\" : ["                                                      "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_internal\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"/A/article1.html is an absolute path link. Article: abspath_link.html\"," "\n"
      "      \"link\" : \"/A/article1.html\","                              "\n"
      "      \"path\" : \"abspath_link.html\""                              "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_internal\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Dangling link(s) in article 'dangling_link.html':\\n  - 'A/non_existent.html' (resolves to 'A/non_existent.html')\\n\"," "\n"
      "      \"links\" : ["                                                 "\n"
      "        \"A/non_existent.html\""                                     "\n"
      "      ],"                                                            "\n"
      "      \"normalized_link\" : \"A/non_existent.html\","                "\n"
      "      \"path\" : \"dangling_link.html\""                             "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_empty\","                                    "\n"
      "      \"level\" : \"WARNING\","                                      "\n"
      "      \"message\" : \"Found 1 empty links in article: empty_link.html\"," "\n"
      "      \"count\" : \"1\","                                            "\n"
      "      \"path\" : \"empty_link.html\""                                "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_internal\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"../../oops.html is out of bounds. Article: outofbounds_link.html\"," "\n"
      "      \"link\" : \"../../oops.html\","                               "\n"
      "      \"path\" : \"outofbounds_link.html\""                          "\n"
      "    }"                                                               "\n"
      "  ],"                                                                "\n"
      "  \"status\" : false"                                                "\n"
      "}"                                                                   "\n"
    );

    for (const char* quick_flag : {"--quick", "-Q"})
    {
        CapturedStdout zimcheck_output;
        ASSERT_EQ(1, zimcheck({"zimcheck", "-U", quick_flag, "--json", POOR_ZIMFILE}));
        ASSERT_EQ(expected_json, std::string(zimcheck_output));
    }
}

TEST(zimcheck, redundant_poorzimfile)
{
    const std::string expected_stdout(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[INFO] Searching for redundant articles..." "\n"
      "  Verifying Similar Articles for redundancies..." "\n"
      "[WARNING] Redundant Data: article1.html and redundant_article.html" "\n"
      "[INFO] Overall Test Status: Pass" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
    );

    test_zimcheck_single_option(
        {"-R", "--redundant"},
        POOR_ZIMFILE,
        0,
        expected_stdout,
        EMPTY_STDERR
    );
}

TEST(zimcheck, redirect_loop_poorzimfile)
{
  const std::string expected_output(
    "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
    "[INFO] Zimcheck version is " VERSION "\n"
    "[WARNING] Integrity check is skipped. Any detected errors may in fact be due to corrupted/invalid data.\n"
    "[INFO] Checking for redirect loops..." "\n"
    "[ERROR] Redirect Loop: Redirect loop exists from entry redirect_loop.html" "\n"
    "\n"
    "[ERROR] Redirect Loop: Redirect loop exists from entry redirect_loop2.html" "\n"
    "\n"
    "[ERROR] Redirect Loop: Redirect loop exists from entry redirect_loop3.html" "\n"
    "\n"
    "[INFO] Overall Test Status: Fail" "\n"
    "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
  );

  test_zimcheck_single_option(
    {"-L", "--redirect_loop"},
    POOR_ZIMFILE,
    1,
    expected_output,
    EMPTY_STDERR
  );
}

const std::string ALL_CHECKS_OUTPUT_ON_POORZIMFILE(
      "[INFO] Checking zim file data/zimfiles/poor.zim" "\n"
      "[INFO] Zimcheck version is " VERSION "\n"
      "[INFO] Verifying ZIM-archive structure integrity..." "\n"
      "[INFO] Avoiding redundant checksum test (already performed by the integrity check)." "\n"
      "[INFO] Checking metadata..." "\n"
      "[ERROR] Metadata: Missing mandatory metadata: Title" "\n"
      "[ERROR] Metadata: Missing mandatory metadata: Description" "\n"
      "[ERROR] Metadata: Missing mandatory metadata: Illustration_48x48@1" "\n"
      "[ERROR] Metadata: Language must contain at least 3 characters" "\n"
      "[ERROR] Metadata: Language doesn't match regex: ^\\w{3}(,\\w{3})*$" "\n"
      "[INFO] Searching for Favicon..." "\n"
      "[ERROR] Favicon: Favicon is missing" "\n"
      "[INFO] Searching for main page..." "\n"
      "[ERROR] Main Page: Main Page Index stored in Archive Header: 4294967295" "\n"
      "[INFO] Verifying Articles' content..." "\n"
      "[ERROR] Internal URL: /A/article1.html is an absolute path link. Article: abspath_link.html" "\n"
      "[ERROR] Internal URL: Dangling link(s) in article 'dangling_link.html':" "\n"
      "  - 'A/non_existent.html' (resolves to 'A/non_existent.html')" "\n"
      "\n"
      "[ERROR] Internal URL: Dangling link(s) in article 'dangling_link.html':" "\n"
      "  - 'A/removed.html' (resolves to 'A/removed.html')" "\n"
      "\n"
      "[ERROR] Empty Article: Entry empty.html is empty" "\n"
      "[WARNING] Empty link: Found 1 empty links in article: empty_link.html" "\n"
      "[ERROR] External URL: http://a.io/pic.png is an external dependence in article external_image_http.html" "\n"
      "[ERROR] External URL: https://a.io/pic.png is an external dependence in article external_image_https.html" "\n"
      "[ERROR] External URL: //a.io/pic.png is an external dependence in article external_image_protocol_relative.html" "\n"
      "[ERROR] External URL: http://a.io/img.png is an external dependence in article multi_external_src.html" "\n"
      "[ERROR] External URL: http://example.com/ is an external dependence in article multi_external_src.html" "\n"
      "[ERROR] Internal URL: ../../oops.html is out of bounds. Article: outofbounds_link.html" "\n"
      "[INFO] Searching for redundant articles..." "\n"
      "  Verifying Similar Articles for redundancies..." "\n"
      "[WARNING] Redundant Data: article1.html and redundant_article.html" "\n"
      "[INFO] Checking for redirect loops..." "\n"
      "[ERROR] Redirect Loop: Redirect loop exists from entry redirect_loop.html" "\n"
      "\n"
      "[ERROR] Redirect Loop: Redirect loop exists from entry redirect_loop2.html" "\n"
      "\n"
      "[ERROR] Redirect Loop: Redirect loop exists from entry redirect_loop3.html" "\n"
      "\n"
      "[INFO] Overall Test Status: Fail" "\n"
      "[INFO] Total time taken by zimcheck: <3 seconds." "\n"
);

TEST(zimcheck, nooptions_poorzimfile)
{
    CapturedStdout zimcheck_output;
    ASSERT_EQ(1, zimcheck({"zimcheck", POOR_ZIMFILE}));

    ASSERT_EQ(ALL_CHECKS_OUTPUT_ON_POORZIMFILE, std::string(zimcheck_output));
}

TEST(zimcheck, all_checks_poorzimfile)
{
    test_zimcheck_single_option(
        {"-A", "--all"},
        POOR_ZIMFILE,
        1,
        ALL_CHECKS_OUTPUT_ON_POORZIMFILE,
        EMPTY_STDERR
    );
}

TEST(zimcheck, json_bad_checksum)
{
    CapturedStdout zimcheck_output;
    ASSERT_EQ(1, zimcheck({
      "zimcheck",
      "--json",
      "-C",
      "data/zimfiles/bad_checksum.zim"
    }));

    ASSERT_EQ(
      "{"                                                                   "\n"
      "  \"zimcheck_version\" : \"" VERSION "\","                           "\n"
      "  \"checks\" : ["                                                    "\n"
      "    \"checksum\""                                                    "\n"
      "  ],"                                                                "\n"
      "  \"file_name\" : \"data/zimfiles/bad_checksum.zim\","               "\n"
      "  \"file_uuid\" : \"00000000-0000-0000-0000-000000000000\","         "\n"
      "  \"logs\" : ["                                                      "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"checksum\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"ZIM Archive Checksum in archive: 00000000000000000000000000000000\\n\"," "\n"
      "      \"archive_checksum\" : \"00000000000000000000000000000000\""   "\n"
      "    }"                                                               "\n"
      "  ],"                                                                "\n"
      "  \"status\" : false"                                                "\n"
      "}"                                                                   "\n"
      , std::string(zimcheck_output)
    );
}

TEST(zimcheck, json_poorzimfile)
{
    CapturedStdout zimcheck_output;
    ASSERT_EQ(1, zimcheck({"zimcheck", "--json", POOR_ZIMFILE}));

    ASSERT_EQ(
      "{"                                                                   "\n"
      "  \"zimcheck_version\" : \"" VERSION "\","                           "\n"
      "  \"checks\" : ["                                                    "\n"
      "    \"checksum\","                                                   "\n"
      "    \"integrity\","                                                  "\n"
      "    \"empty\","                                                      "\n"
      "    \"metadata\","                                                   "\n"
      "    \"favicon\","                                                    "\n"
      "    \"main_page\","                                                  "\n"
      "    \"redundant\","                                                  "\n"
      "    \"url_internal\","                                               "\n"
      "    \"url_external\","                                               "\n"
      "    \"url_empty\","                                                  "\n"
      "    \"redirect\","                                                   "\n"
      "    \"mime_type\""                                                   "\n"
      "  ],"                                                                "\n"
      "  \"file_name\" : \"data/zimfiles/poor.zim\","                       "\n"
      "  \"file_uuid\" : \"00000000-0000-0000-0000-000000000000\","         "\n"
      "  \"logs\" : ["                                                      "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"metadata\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Missing mandatory metadata: Title\","          "\n"
      "      \"error\" : \"Missing mandatory metadata: Title\""             "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"metadata\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Missing mandatory metadata: Description\","    "\n"
      "      \"error\" : \"Missing mandatory metadata: Description\""       "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"metadata\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Missing mandatory metadata: Illustration_48x48@1\"," "\n"
      "      \"error\" : \"Missing mandatory metadata: Illustration_48x48@1\""    "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"metadata\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Language must contain at least 3 characters\"," "\n"
      "      \"error\" : \"Language must contain at least 3 characters\""    "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"metadata\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Language doesn't match regex: ^\\\\w{3}(,\\\\w{3})*$\"," "\n"
      "      \"error\" : \"Language doesn't match regex: ^\\\\w{3}(,\\\\w{3})*$\""    "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"favicon\","                                      "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Favicon is missing\""                          "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"main_page\","                                    "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Main Page Index stored in Archive Header: 4294967295\"," "\n"
      "      \"main_page_index\" : \"4294967295\""                          "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_internal\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"/A/article1.html is an absolute path link. Article: abspath_link.html\"," "\n"
      "      \"link\" : \"/A/article1.html\","                               "\n"
      "      \"path\" : \"abspath_link.html\""                          "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_internal\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Dangling link(s) in article 'dangling_link.html':\\n  - 'A/non_existent.html' (resolves to 'A/non_existent.html')\\n\"," "\n"
      "      \"links\" : ["                                                 "\n"
      "        \"A/non_existent.html\""                                     "\n"
      "      ],"                                                            "\n"
      "      \"normalized_link\" : \"A/non_existent.html\","                "\n"
      "      \"path\" : \"dangling_link.html\""                             "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_internal\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Dangling link(s) in article 'dangling_link.html':\\n  - 'A/removed.html' (resolves to 'A/removed.html')\\n\"," "\n"
      "      \"links\" : ["                                                 "\n"
      "        \"A/removed.html\""                                       "\n"
      "      ],"                                                            "\n"
      "      \"normalized_link\" : \"A/removed.html\","                  "\n"
      "      \"path\" : \"dangling_link.html\""                             "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"empty\","                                        "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Entry empty.html is empty\","                  "\n"
      "      \"path\" : \"empty.html\""                                     "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_empty\","                                    "\n"
      "      \"level\" : \"WARNING\","                                      "\n"
      "      \"message\" : \"Found 1 empty links in article: empty_link.html\"," "\n"
      "      \"count\" : \"1\","                                            "\n"
      "      \"path\" : \"empty_link.html\""                                "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_external\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"http://a.io/pic.png is an external dependence in article external_image_http.html\"," "\n"
      "      \"link\" : \"http://a.io/pic.png\","                           "\n"
      "      \"path\" : \"external_image_http.html\""                             "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_external\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"https://a.io/pic.png is an external dependence in article external_image_https.html\"," "\n"
      "      \"link\" : \"https://a.io/pic.png\","                           "\n"
      "      \"path\" : \"external_image_https.html\""                             "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_external\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"//a.io/pic.png is an external dependence in article external_image_protocol_relative.html\"," "\n"
      "      \"link\" : \"//a.io/pic.png\","                           "\n"
      "      \"path\" : \"external_image_protocol_relative.html\""                             "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_external\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"http://a.io/img.png is an external dependence in article multi_external_src.html\"," "\n"
      "      \"link\" : \"http://a.io/img.png\","                           "\n"
      "      \"path\" : \"multi_external_src.html\""                        "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_external\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"http://example.com/ is an external dependence in article multi_external_src.html\"," "\n"
      "      \"link\" : \"http://example.com/\","                           "\n"
      "      \"path\" : \"multi_external_src.html\""                        "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"url_internal\","                                 "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"../../oops.html is out of bounds. Article: outofbounds_link.html\"," "\n"
      "      \"link\" : \"../../oops.html\","                               "\n"
      "      \"path\" : \"outofbounds_link.html\""                          "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"redundant\","                                    "\n"
      "      \"level\" : \"WARNING\","                                      "\n"
      "      \"message\" : \"article1.html and redundant_article.html\","   "\n"
      "      \"path1\" : \"article1.html\","                                "\n"
      "      \"path2\" : \"redundant_article.html\""                        "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"redirect\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Redirect loop exists from entry redirect_loop.html\\n\"," "\n"
      "      \"entry_path\" : \"redirect_loop.html\""                       "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"redirect\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Redirect loop exists from entry redirect_loop2.html\\n\"," "\n"
      "      \"entry_path\" : \"redirect_loop2.html\""                      "\n"
      "    },"                                                              "\n"
      "    {"                                                               "\n"
      "      \"check\" : \"redirect\","                                     "\n"
      "      \"level\" : \"ERROR\","                                        "\n"
      "      \"message\" : \"Redirect loop exists from entry redirect_loop3.html\\n\"," "\n"
      "      \"entry_path\" : \"redirect_loop3.html\""                      "\n"
      "    }"                                                               "\n"
      "  ],"                                                                "\n"
      "  \"status\" : false"                                                "\n"
      "}"                                                                   "\n"
      , std::string(zimcheck_output));
}

TEST(zimfilechecks, html_encoding_valid)
{
    for (const auto& html : {
        "<meta charset=\"utf-8\"><p>caf\xc3\xa9 \xe4\xb8\xad \xf0\x9f\x98\x80</p>",
        "<META CHARSET='UTF-8'>",
        "<meta content='text/html; charset=UTF-8' http-equiv='Content-Type'>"
    }) {
        ErrorLogger logger;
        test_html_encoding("page.html", html, logger);
        EXPECT_TRUE(logger.overallStatus()) << html;
    }
}

TEST(zimfilechecks, html_encoding_invalid_declaration)
{
    for (const auto& html : {
        "<p>No declaration</p>",
        "<meta charset='windows-1252'>",
        "<!-- <meta charset='utf-8'> -->",
        "<script>var x = \"<meta charset='utf-8'>\";</script>",
        "<meta data-charset='utf-8'>",
        "<meta charset='utf-8'><meta charset='iso-8859-1'>"
    }) {
        CapturedStdout output;
        ErrorLogger logger;
        test_html_encoding("page.html", html, logger);
        EXPECT_FALSE(logger.overallStatus());
        EXPECT_NE(std::string(output).find("lacks a valid UTF-8 declaration"),
                  std::string::npos);
    }
}

TEST(zimfilechecks, html_encoding_invalid_bytes)
{
    for (const auto& sequence : {
        "\xc3\x28", "\x80", "\xc0\xaf", "\xed\xa0\x80",
        "\xf4\x90\x80\x80", "\xe2\x82"
    }) {
        CapturedStdout output;
        ErrorLogger logger;
        test_html_encoding("page.html",
                           std::string("<meta charset=utf-8>") + sequence,
                           logger);
        EXPECT_FALSE(logger.overallStatus());
        EXPECT_NE(std::string(output).find("contains invalid UTF-8"),
                  std::string::npos);
    }
}

TEST(zimfilechecks, html_encoding_late_declaration)
{
    CapturedStdout output;
    ErrorLogger logger;
    test_html_encoding("page.html", std::string(1024, ' ') +
                      "<meta charset=utf-8>", logger);
    EXPECT_FALSE(logger.overallStatus());
}
