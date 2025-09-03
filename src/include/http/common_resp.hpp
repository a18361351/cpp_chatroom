#ifndef GATEWAY_COMMON_RESP_HEADER
#define GATEWAY_COMMON_RESP_HEADER

#include <json/value.h>
#include <jsoncpp/json/json.h>

#include <boost/beast/http/string_body.hpp>
#include <boost/beast/version.hpp>

namespace chatroom::gateway {

// Returns a bad request response (400)
template <typename Body>
boost::beast::http::response<boost::beast::http::string_body> BadRequest(boost::beast::http::request<Body> &&req,
                                                                         const std::string &prompt) {
    boost::beast::http::response<boost::beast::http::string_body> res{boost::beast::http::status::bad_request,
                                                                      req.version()};
    res.set(boost::beast::http::field::server, BOOST_BEAST_VERSION_STRING);
    res.set(boost::beast::http::field::content_type, "application/json");
    res.keep_alive(req.keep_alive());

    Json::Value error_resp;
    Json::StreamWriterBuilder writer;
    error_resp["result"] = "error";
    error_resp["message"] = prompt;

    res.body() = Json::writeString(writer, error_resp);
    res.prepare_payload();
    return res;
}

// Returns a forbidden response (403)
template <typename Body>
boost::beast::http::response<boost::beast::http::string_body> ForbiddenRequest(boost::beast::http::request<Body> &&req,
                                                                               const std::string &prompt) {
    boost::beast::http::response<boost::beast::http::string_body> res{boost::beast::http::status::forbidden,
                                                                      req.version()};
    res.set(boost::beast::http::field::server, BOOST_BEAST_VERSION_STRING);
    res.set(boost::beast::http::field::content_type, "application/json");
    res.keep_alive(req.keep_alive());

    Json::Value error_resp;
    Json::StreamWriterBuilder writer;
    error_resp["result"] = "error";
    error_resp["message"] = prompt;

    res.body() = Json::writeString(writer, error_resp);
    res.prepare_payload();
    return res;
}

// Returns a not found response (404)
template <typename Body>
boost::beast::http::response<boost::beast::http::string_body> NotFound(boost::beast::http::request<Body> &&req) {
    boost::beast::http::response<boost::beast::http::string_body> res{boost::beast::http::status::not_found,
                                                                      req.version()};
    res.set(boost::beast::http::field::server, BOOST_BEAST_VERSION_STRING);
    res.set(boost::beast::http::field::content_type, "application/json");
    res.keep_alive(req.keep_alive());

    Json::Value error_resp;
    Json::StreamWriterBuilder writer;
    error_resp["result"] = "error";
    error_resp["message"] = "The resource '" + std::string(req.target()) + "' was not found.";

    res.body() = Json::writeString(writer, error_resp);
    res.prepare_payload();
    return res;
}

// Returns a server error response (500)
template <typename Body>
boost::beast::http::response<boost::beast::http::string_body> ServerError(boost::beast::http::request<Body> &&req,
                                                                          const std::string &what) {
    boost::beast::http::response<boost::beast::http::string_body> res{boost::beast::http::status::internal_server_error,
                                                                      req.version()};
    res.set(boost::beast::http::field::server, BOOST_BEAST_VERSION_STRING);
    res.set(boost::beast::http::field::content_type, "application/json");
    res.keep_alive(req.keep_alive());

    Json::Value error_resp;
    Json::StreamWriterBuilder writer;
    error_resp["result"] = "error";
    error_resp["message"] = what;

    res.body() = Json::writeString(writer, error_resp);
    res.prepare_payload();
    return res;
};

// Returns a conflict error (409)
template <typename Body>
boost::beast::http::response<boost::beast::http::string_body> RetryLater(boost::beast::http::request<Body> &&req,
                                                                         const std::string &content) {
    boost::beast::http::response<boost::beast::http::string_body> res{boost::beast::http::status::conflict,
                                                                      req.version()};
    res.set(boost::beast::http::field::server, BOOST_BEAST_VERSION_STRING);
    res.set(boost::beast::http::field::content_type, "application/json");
    res.keep_alive(req.keep_alive());

    Json::Value retry_resp;
    Json::StreamWriterBuilder writer;
    retry_resp["result"] = "retry";
    retry_resp["message"] = content;

    res.body() = Json::writeString(writer, retry_resp);
    res.prepare_payload();
    return res;
}

}  // namespace chatroom::gateway

#endif