#include "http/req_handler.hpp"

#include <grpcpp/support/status.h>
#include <json/value.h>
#include <jsoncpp/json/json.h>
#include <jsoncpp/json/writer.h>
#include <sys/types.h>

#include <iostream>

#include "http/common_resp.hpp"

namespace chatroom::gateway {

namespace beast = boost::beast;    // from <boost/beast.hpp>
namespace http = beast::http;      // from <boost/beast/http.hpp>
using tcp = boost::asio::ip::tcp;  // from <boost/asio/ip/tcp.hpp>
using namespace std;

// 解析请求的部分
boost::beast::http::message_generator ReqHandler::RequestHandler(http::request<boost::beast::http::string_body> &&req) {
    switch (req.method()) {
        case http::verb::get:
            return GetHandler(std::move(req));
        case http::verb::post:
            return PostHandler(std::move(req));
        default:
            return BadRequest(std::move(req), "Unsupported HTTP-method for this server");
    }
}

// 对/login的POST请求
boost::beast::http::message_generator ReqHandler::LoginLogic(http::request<boost::beast::http::string_body> &&req) {
    return pipeline_.Process(std::move(req));
}

boost::beast::http::message_generator ReqHandler::PostRegisterLogic(
    http::request<boost::beast::http::string_body> &&req) {
    http::response<http::string_body> resp;
    // 注册逻辑
    // TODO(user): 未来加入验证码功能，以及限流功能，防止恶意注册
    Json::Reader rr;
    Json::Value readed;

    bool ret = rr.parse(req.body(), readed, false);
    if (!ret) {
        spdlog::error("Error occured when parsing json");
        return BadRequest(std::move(req), "Invalid request format");
    }
    string username, passcode;
    try {
        username = readed["username"].asString();
        passcode = readed["passcode"].asString();
    } catch (...) {
        spdlog::error("JSON format doesn't match");
        return BadRequest(std::move(req), "Invalid request format");
    }
    uint64_t uid = uid_gen_.Generate();
    spdlog::info("Attempt to register a new user {}", username);
    int db_ret = dbm_->RegisterNew(username, passcode, uid);
    switch (db_ret) {
        case GATEWAY_SUCCESS:
            spdlog::info("User {} registered successfully, uid = {}", username, uid);
            break;
        case GATEWAY_REG_ALREADY_EXIST:
            spdlog::info("Duplicated register attempt by username {}", username);
            return ForbiddenRequest(std::move(req), "Username already exists");
        case GATEWAY_MYSQL_SERVER_ERROR:
            spdlog::error("Mysql server error when user {} register", username);
            return ServerError(std::move(req), "MySQL server error");
        case GATEWAY_UNKNOWN_ERROR:
        default:
            spdlog::error("Unknown error when user {} register", username);
            return ServerError(std::move(req), "Server error");
    }
    Json::Value resp_json;
    Json::StreamWriterBuilder writer;
    resp_json["result"] = 0;
    resp_json["message"] = "success";

    resp.set(http::field::server, BOOST_BEAST_VERSION_STRING);
    resp.set(http::field::content_type, "application/json");
    resp.result(http::status::ok);
    resp.keep_alive(req.keep_alive());
    resp.body() = Json::writeString(writer, resp_json);
    resp.prepare_payload();
    return resp;
}

boost::beast::http::message_generator ReqHandler::PingLogic(http::request<boost::beast::http::string_body> &&req) {
    http::response<http::string_body> resp;
    resp.set(http::field::server, BOOST_BEAST_VERSION_STRING);
    resp.set(http::field::content_type, "text/html");
    resp.result(http::status::ok);
    resp.keep_alive(req.keep_alive());
    resp.body() = "pong";
    resp.prepare_payload();
    return resp;
}

boost::beast::http::message_generator ReqHandler::PostHandler(http::request<boost::beast::http::string_body> &&req) {
    // GET METHOD
    if (req.target() == "/login") {
        return LoginLogic(std::move(req));
    } else if (req.target() == "/register") {
        return PostRegisterLogic(std::move(req));
    } else if (req.target() == "/ping") {
        return PingLogic(std::move(req));
    } else {
        return NotFound(std::move(req));
    }
}

boost::beast::http::message_generator ReqHandler::GetHandler(http::request<boost::beast::http::string_body> &&req) {
    // GET METHOD
    http::response<http::string_body> resp;
    if (req.target() == "/login") {
        return BadRequest(std::move(req), "Bad method for login");
    } else if (req.target() == "/register") {
        return BadRequest(std::move(req), "Bad method for register");
    } else if (req.target() == "/ping") {
        return PingLogic(std::move(req));
    } else {
        return NotFound(std::move(req));
    }
}

ReqHandler::ReqHandler(std::shared_ptr<DBM> dbm, std::shared_ptr<RedisMgr> redis, std::shared_ptr<StatusRPCClient> rpc,
                       uint pool_size, uint16_t worker_id)
    : dbm_(std::move(dbm)),
      redis_(std::move(redis)),
      rpc_(std::move(rpc)),
      uid_gen_(worker_id, 1577836800000),
      pool_(pool_size) {
    InitPipeline(pipeline_, dbm_, rpc_, redis_);
}

}  // namespace chatroom::gateway
