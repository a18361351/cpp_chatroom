#include "http/req_handler.hpp"

#include <grpcpp/support/status.h>
#include <json/value.h>
#include <jsoncpp/json/json.h>
#include <jsoncpp/json/writer.h>
#include <sys/types.h>

#include <iostream>

#include "http/common_resp.hpp"
#include "http/register_logic.hpp"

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
    return reg_pl_.Process(std::move(req));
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
    InitRegPipeline(reg_pl_, dbm_, worker_id);
}

}  // namespace chatroom::gateway
