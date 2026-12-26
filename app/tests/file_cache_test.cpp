// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The DeckCast authors
#include "file_cache.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <fstream>
#include <map>
#include <string>
#include <system_error>

#include "../../libs/player/tests/test_util.hpp"

namespace dc::screen::app {
namespace {

namespace fs = std::filesystem;

/// The files of a program, for all clients of a test.
struct FakeProgram {
    std::map<std::string, std::string> files;  ///< The body for each path.
    std::atomic<int> requests{0};
    std::atomic<bool> away{false};
};

/// A client that gives the files of a FakeProgram.
class FakeClient final : public net::HttpClient {
public:
    /// Keeps the program.
    explicit FakeClient(FakeProgram& program) : program_(program) {}

    /// Checks the token and looks for the path.
    Result<net::HttpResponse> send(const net::HttpRequest& request) override {
        ++program_.requests;
        EXPECT_EQ(request.headers.at(0).second, "Bearer secret");
        if (program_.away) {
            return fail(ErrorCode::io, "No answer");
        }
        const auto found = program_.files.find(request.url);
        return found == program_.files.end() ? net::HttpResponse{404, {}, {}, request.url}
                                             : net::HttpResponse{200, {}, found->second, request.url};
    }

    /// Tells the size before the file is there, as the usual client does.
    Result<net::DownloadResult> download(const net::HttpRequest& request, const fs::path& file,
                                         const net::DownloadOptions& options) override {
        const auto response = send(request);
        if (response.ok() && !options.progress(0, response.value().body.size())) {
            return fail(ErrorCode::conflict, "Stopped");
        }
        return HttpClient::download(request, file, options);
    }

private:
    FakeProgram& program_;
};

/// Gives a folder for the test that runs now. The tests can run at the same time, so each one needs its own.
fs::path own_folder() {
    return test::temp_file(std::string("cache_") + ::testing::UnitTest::GetInstance()->current_test_info()->name());
}

/// A cache in a new folder.
class FileCacheTest : public ::testing::Test {
protected:
    /// Removes the folder of an earlier test.
    void SetUp() override { fs::remove_all(folder_); }
    /// Removes the folder.
    void TearDown() override { fs::remove_all(folder_); }

    /// Makes a cache with the usual program.
    std::unique_ptr<FileCache> open(u64 limit = 1000) {
        auto cache = std::make_unique<FileCache>(
            folder_, limit, [this](const client::PairedServer&) { return std::make_unique<FakeClient>(program_); });
        cache->set_program({"https://vox:1", "key", "secret", "Bar", "Vox"});
        return cache;
    }

    /// Adds a file to the program.
    void lend(const std::string& id, usize size) {
        program_.files["https://vox:1/api/v1/screens/files/" + id] = std::string(size, 'x');
    }

    fs::path folder_{own_folder()};
    FakeProgram program_;
};

/// A file comes one time, also after a new start of the player.
TEST_F(FileCacheTest, CopiesEachFileOneTime) {
    lend("a.mp4", 10);
    {
        const auto cache = open();
        cache->want({"a.mp4"});
        ASSERT_TRUE(test::wait_for([&] { return cache->find("a.mp4").has_value(); }));
        EXPECT_FALSE(cache->copying());
        EXPECT_EQ(fs::file_size(*cache->find("a.mp4")), 10U);
        EXPECT_FALSE(cache->find("b.mp4").has_value());
    }
    const auto cache = open();
    cache->want({"a.mp4"});
    EXPECT_TRUE(cache->find("a.mp4").has_value());
    EXPECT_EQ(program_.requests, 2) << "the fake download sends two requests";
}

/// A file that the program does not have gives an error, and does not stop the other files.
TEST_F(FileCacheTest, ContinuesAfterABadFile) {
    lend("good.mp4", 10);
    const auto cache = open();
    cache->want({"bad.mp4", "good.mp4"});
    ASSERT_TRUE(test::wait_for([&] { return cache->find("good.mp4").has_value(); }));
    EXPECT_TRUE(cache->copying());
    ASSERT_TRUE(test::wait_for([&] { return !cache->error().empty(); }));
    cache->want({"good.mp4"});
    EXPECT_FALSE(cache->copying());
    EXPECT_EQ(cache->error(), "");
}

/// The copy starts when the program is there again.
TEST_F(FileCacheTest, TriesAgain) {
    lend("a.mp4", 10);
    program_.away = true;
    const auto cache = open();
    cache->want({"a.mp4"});
    ASSERT_TRUE(test::wait_for([&] { return !cache->error().empty(); }));
    program_.away = false;
    EXPECT_TRUE(test::wait_for([&] { return cache->find("a.mp4").has_value(); }));
    EXPECT_EQ(cache->error(), "");
}

/// A folder that somebody removed comes back.
TEST_F(FileCacheTest, MakesItsFolderAgain) {
    lend("a.mp4", 10);
    lend("b.mp4", 10);
    const auto cache = open();
    cache->want({"a.mp4"});
    ASSERT_TRUE(test::wait_for([&] { return cache->find("a.mp4").has_value(); }));
    fs::remove_all(folder_);
    cache->want({"b.mp4"});
    EXPECT_TRUE(test::wait_for([&] { return cache->find("b.mp4").has_value(); }));
}

/// The oldest file goes first, and a file that the screen needs never goes.
TEST_F(FileCacheTest, RemovesTheOldestFiles) {
    fs::create_directories(folder_);
    const auto now = fs::file_time_type::clock::now();
    int age = 3;
    for (const char* name : {"oldest.mp4", "old.mp4", "used.mp4"}) {
        std::ofstream(folder_ / name) << std::string(40, 'x');
        fs::last_write_time(folder_ / name, now - std::chrono::hours(age--));
    }
    lend("new.mp4", 50);
    const auto cache = open(130);
    cache->want({"used.mp4", "new.mp4"});
    ASSERT_TRUE(test::wait_for([&] { return cache->find("new.mp4").has_value(); }));
    EXPECT_FALSE(fs::exists(folder_ / "oldest.mp4"));
    EXPECT_TRUE(fs::exists(folder_ / "old.mp4")) << "there is space for it";
    EXPECT_TRUE(fs::exists(folder_ / "used.mp4"));
}

}  // namespace
}  // namespace dc::screen::app
