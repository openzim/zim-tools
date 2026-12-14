/*
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * is provided AS IS, WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, and
 * NON-INFRINGEMENT.  See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA
 *
 */

#include <unistd.h>
#include <iostream>
#include <magic.h>

#include <zim/archive.h>

#include "gtest/gtest.h"

#include "../src/zimwriterfs/zimcreatorfs.h"
#include "../src/zimwriterfs/tools.h"
#include "../src/tools.h"


// stub from zimwriterfs.cpp
bool inflateHtmlFlag = false;
bool isVerbose() { return false; }


class TempFile
{
public:
  TempFile(const char *name) { _name = "/tmp/"; _name += name; }
  ~TempFile() { unlink(_name.c_str()); }
  const char *path() { return _name.c_str(); }
private:
  std::string _name;
};


TEST(ZimCreatorFSTest, MinimalZim)
{
  std::string directoryPath = "data/minimal-content";
  ZimCreatorFS zimCreator(directoryPath);
  zimCreator.setMainPath("index.html");

  TempFile out("minimal.zim");

  zimCreator.startZimCreation(out.path());
  zimCreator.visitDirectory(directoryPath);

  zimCreator.addRedirection("index.html", "Start page", "hello.html");

  zimCreator.finishZimCreation();

  // verify the created .zim file with 'zimdump'
  zim::Archive archive(out.path());
  EXPECT_EQ(archive.getEntryCount(), 3u);

  auto e1 = archive.getEntryByPath("index.html");
  EXPECT_TRUE(e1.isRedirect());

  auto e2 = e1.getRedirectEntry();
  EXPECT_EQ(e2.getTitle(), "HTML title tag content");
}

TEST(ZimCreatorFSTest, SymlinkShouldCreateRedirectEntry)
{
  std::string directoryPath = "data/with-symlink";
  ZimCreatorFS zimCreator(directoryPath);
  zimCreator.setMainPath("hello.html");

  TempFile out("with-symlink.zim");

  zimCreator.startZimCreation(out.path());
  zimCreator.visitDirectory(directoryPath);
  zimCreator.finishZimCreation();


  // VERIFY the created .zim file with 'zimdump'
  zim::Archive archive(out.path());
  EXPECT_EQ(archive.getEntryCount(), 3u);

  auto e1 = archive.getEntryByPath("symlink.html");
  EXPECT_TRUE(e1.isRedirect());

  auto e2 = e1.getRedirectEntry();
  EXPECT_EQ(e2.getTitle(), "Another HTML file");

  EXPECT_FALSE(archive.hasEntryByPath("symlink-outside.html"));

  EXPECT_FALSE(archive.hasEntryByPath("symlink-not-existing.html"));

  EXPECT_FALSE(archive.hasEntryByPath("symlink-self.html"));
}

TEST(ZimCreatorFSTest, ThrowsErrorIfDirectoryNotExist)
{
  EXPECT_THROW({
    ZimCreatorFS zimCreator("Non-existing-dir");
  }, std::invalid_argument );
}

bool operator==(const Redirect& a, const Redirect& b) {
  return a.path == b.path && a.title == b.title && a.target == b.target;
}

TEST(ZimCreatorFSTest, ParseRedirect)
{
  {
  std::stringstream ss;
  ss << "path\ttitle\ttarget\n";
  ss << "A/path/to/somewhere\tAn amazing title\tAnother/path";

  std::vector<Redirect> found;
  parse_redirectArticles(
    ss,
    [&](Redirect redirect)
     {found.push_back(redirect);}
  );

  const std::vector<Redirect> expected {
    {"path", "title", "target"},
    {"A/path/to/somewhere", "An amazing title", "Another/path"}
  };
  EXPECT_EQ(found, expected);
  }


  {
    std::stringstream ss;
    ss << "A/path\tOups, no target";
    EXPECT_THROW({
      parse_redirectArticles(
            ss,
            [&](Redirect redirect)
             {}
          );
    }, std::runtime_error);
  }

  {
      std::stringstream ss;
      ss << "A/path\ttitle\ttarget\tOups, too many tabs\n";
      EXPECT_THROW({
        parse_redirectArticles(
              ss,
              [&](Redirect redirect)
               {}
            );
      }, std::runtime_error);
    }
}


TEST(ZimwriterfsTools, extractRedirectUrlFromHtmlHeadValue)
{
  EXPECT_EQ(extractRedirectUrlFromHtmlHeadValue("0;URL=../../../../404.html"), "../../../../404.html");
  EXPECT_EQ(extractRedirectUrlFromHtmlHeadValue(" 0 ; URL=home "), "home");
  EXPECT_EQ(extractRedirectUrlFromHtmlHeadValue(" 22 ;url=homepage.html "), "homepage.html");
  EXPECT_EQ(extractRedirectUrlFromHtmlHeadValue(" 22 ,url ='https://www.kiwix.org/' "), "https://www.kiwix.org/");
  EXPECT_EQ(extractRedirectUrlFromHtmlHeadValue("0.5;url=\"//kiwix.org/privacy\" "), "//kiwix.org/privacy");
  EXPECT_EQ(extractRedirectUrlFromHtmlHeadValue("0;./Elizabeth_II"), "./Elizabeth_II");
}

namespace {

const std::string redirectDataDir = "data/redirect-fragment";

std::string refreshPage(const std::string& target)
{
  return "<!DOCTYPE html>\n<html>\n<head>\n"
         "<title>Birth of Elizabeth II</title>\n"
         "<meta http-equiv=\"refresh\" content=\"0;URL=" + target + "\" />\n"
         "</head>\n<body></body>\n</html>\n";
}

} // unnamed namespace

TEST(ZimCreatorFSTest, RedirectWithFragmentStaysHtmlItem)
{
  ZimCreatorFS zimCreator(redirectDataDir);
  std::string title;
  std::string html = refreshPage("./Elizabeth_II#Early_life");


  EXPECT_EQ(zimCreator.parseAndAdaptHtml(html, title, "Birth_of_Elizabeth_II"), "");
  EXPECT_EQ(title, "Birth of Elizabeth II");
}

TEST(ZimCreatorFSTest, RedirectWithoutFragmentIsNativeRedirect)
{
  ZimCreatorFS zimCreator(redirectDataDir);
  std::string title;
  std::string html = refreshPage("./Elizabeth_II");

  EXPECT_EQ(zimCreator.parseAndAdaptHtml(html, title, "Plain_redirect"), "Elizabeth_II");
}

TEST(ZimCreatorFSTest, SamePageFragmentStaysHtmlItem)
{
  ZimCreatorFS zimCreator(redirectDataDir);
  std::string title;
  std::string html = refreshPage("#Early_life");

  EXPECT_EQ(zimCreator.parseAndAdaptHtml(html, title, "Same_page_refresh"), "");
}

TEST(ZimCreatorFSTest, RedirectToMissingPageStillThrows)
{
  ZimCreatorFS zimCreator(redirectDataDir);
  std::string title;

  std::string withFragment = refreshPage("./Missing_page#Section");
  EXPECT_THROW(zimCreator.parseAndAdaptHtml(withFragment, title, "Birth_of_Elizabeth_II"),
               std::runtime_error);

  std::string withoutFragment = refreshPage("./Missing_page");
  EXPECT_THROW(zimCreator.parseAndAdaptHtml(withoutFragment, title, "Plain_redirect"),
               std::runtime_error);
}

TEST(ZimCreatorFSTest, HtmlRedirectsInCreatedZim)
{
  ZimCreatorFS zimCreator(redirectDataDir);
  zimCreator.setMainPath("Elizabeth_II");

  TempFile out("redirect-fragment.zim");

  zimCreator.startZimCreation(out.path());
  zimCreator.visitDirectory(redirectDataDir);
  zimCreator.finishZimCreation();

  zim::Archive archive(out.path());

  auto plain = archive.getEntryByPath("Plain_redirect");
  EXPECT_TRUE(plain.isRedirect());
  EXPECT_EQ(plain.getRedirectEntry().getPath(), "Elizabeth_II");

  EXPECT_FALSE(archive.getEntryByPath("Birth_of_Elizabeth_II").isRedirect());
  EXPECT_FALSE(archive.getEntryByPath("Same_page_refresh").isRedirect());
}