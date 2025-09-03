#include "http/login_logic.hpp"

#include "http/common_resp.hpp"
#include "http/req_handler.hpp"
#include "jsoncpp/json/json.h"
#include "log/log_manager.hpp"

// login_logic.cpp: 解耦登录过程的各个步骤，管道模式+责任链模式+装饰器模式的尝试

namespace chatroom::gateway {

namespace http = boost::beast::http;

using Request = boost::beast::http::request<boost::beast::http::string_body>;
using Response = boost::beast::http::response<boost::beast::http::string_body>;
using StringBody = boost::beast::http::string_body;

void InitPipeline(PipelineProcessor &pl, const std::shared_ptr<DBM> &dbm, const std::shared_ptr<StatusRPCClient> &rpc,
                  const std::shared_ptr<RedisMgr> &redis) {
    std::vector<std::unique_ptr<LoginStep>> steps;

    // 在未来，这些步骤可以动态添加并修改
    // - 解析用户请求
    // - 从数据库/服务中验证用户登录信息
    // - 从状态服务器获取负载最低的服务器地址（负载均衡）
    // - 更新用户的登录状态
    // - 处理用户的登录请求（检查是否已登录，发送下线消息）
    // - 生成响应给客户端

    // 未来可能加入的模块
    // - 统计模块
    // - 全局限流模块
    // - 单IP限制模块
    // - ……
    steps.emplace_back(std::make_unique<ReqParser>());
    steps.emplace_back(std::make_unique<Verifier>(dbm));
    steps.emplace_back(std::make_unique<Balancer>(rpc));
    steps.emplace_back(std::make_unique<UserStatusUpdater>(redis));
    steps.emplace_back(std::make_unique<UserLoginLogic>(redis));
    steps.emplace_back(std::make_unique<RespGenerator>(redis));

    pl.ConstructPipeline(std::move(steps));
}

http::message_generator PipelineProcessor::Process(Request &&req) {
    LoginCtx ctx(std::move(req));
    for (auto &step : steps_) {
        if (!step->Handler(ctx)) {
            break;
        }
    }
    return {std::move(ctx.resp_)};
}
void PipelineProcessor::ConstructPipeline(std::vector<std::unique_ptr<LoginStep>> steps) { steps_ = std::move(steps); }

bool ReqParser::Handler(LoginCtx &ctx) {
    Json::Reader rr;
    Json::Value readed;

    // 从客户端中发送的JSON请求中读取信息
    bool ret = rr.parse(ctx.req_.body(), readed, false);
    if (!ret) {
        spdlog::error("Error occured when parsing json");
        ctx.resp_ = BadRequest(std::move(ctx.req_), "Invalid request format");
        return false;
    }
    try {
        ctx.username_ = readed["username"].asString();
        ctx.passcode_ = readed["passcode"].asString();
    } catch (...) {
        spdlog::error("JSON format doesn't match");
        ctx.resp_ = BadRequest(std::move(ctx.req_), "Invalid request format");
        return false;
    }
    return true;
}
bool Verifier::Handler(LoginCtx &ctx) {
    int db_ret = dbm_->VerifyUserInfo(ctx.username_, ctx.passcode_, ctx.uid_);

    switch (db_ret) {
        case GATEWAY_SUCCESS:
            // 登录成功
            spdlog::info("User {} verified successfully", ctx.username_);  // 身份验证成功，下一步
            break;
        case GATEWAY_USER_NOT_EXIST:
        case GATEWAY_VERIFY_FAILED:
            spdlog::info("Incorrect login attempt by user {}", ctx.username_);
            ctx.resp_ = ForbiddenRequest(std::move(ctx.req_),
                                         "Incorrect login username or password");  // 对客户隐藏具体的错误信息
            return false;
        case GATEWAY_MYSQL_SERVER_ERROR:
            spdlog::error("Mysql server error when user {} login", ctx.username_);
            ctx.resp_ = ServerError(std::move(ctx.req_), "Server error");
            return false;
        case GATEWAY_UNKNOWN_ERROR:
        default:
            spdlog::error("Unknown error when user {} login", ctx.username_);
            ctx.resp_ = ServerError(std::move(ctx.req_), "Server error");
            return false;
    }

    return true;
}
bool Balancer::Handler(LoginCtx &ctx) {
    auto stub = rpc_->GetStatusStub();
    grpc::ClientContext rpc_ctx;
    chatroom::status::MinimalLoadServerReq rpc_req;
    chatroom::status::ServerAddrResp rpc_resp;
    grpc::Status rpc_status = stub->CheckMinimalLoadServer(&rpc_ctx, rpc_req, &rpc_resp);
    if (!rpc_status.ok()) {
        spdlog::error("Status RPC call failed: {}", rpc_status.error_message());
        ctx.resp_ = ServerError(std::move(ctx.req_), "Server error");  // 对客户隐藏具体的错误信息
        return false;
    }
    ctx.server_addr_ = rpc_resp.server_addr();
    return true;
}
bool UserStatusUpdater::Handler(LoginCtx &ctx) {
    if (!redis_->UpdateUserInfo(std::to_string(ctx.uid_), ctx.username_)) {
        spdlog::warn("Redis UpdateUserInfo failed");
    }
    return true;
}
bool UserLoginLogic::Handler(LoginCtx &ctx) {
    // 检查用户的登录状态
    ctx.login_result_ = redis_->UserLoginAttempt(std::to_string(ctx.uid_));
    if (!ctx.login_result_.first) {  // 尝试登录请求失败：用户已登录或无法查询在线状态
        if (!ctx.login_result_.second.has_value()) {
            // 无法查询在线状态
            spdlog::error("Redis UserLoginAttempt failed");
            ctx.resp_ = ServerError(std::move(ctx.req_), "Server error");
            return false;
        }
        if (ctx.login_result_.second.value() == "unset") {
            // 其他用户正在试图登录中！阻止本次登录。
            // TODO(user): 换一个响应码
            spdlog::info("Another client is trying to login!");
            ctx.resp_ = ForbiddenRequest(std::move(ctx.req_), "Another client is trying to login!");
            return false;
        }
        // 否则，就是用户已登录的情况
        // 我们实现的思路为：
        //  1. 通过消息队列，向对应服务器发送下线消息
        //  2. 向客户端发送重试消息，让客户端延迟一段时间重试

        // 发送下线消息
        redis_->SendServerKickCmd(ctx.login_result_.second.value(), ctx.uid_);
        // 向客户端发送重试消息
        ctx.resp_ = RetryLater(std::move(ctx.req_), "User already online, please retry later");
        return false;
    }
    return true;
}
bool RespGenerator::Handler(LoginCtx &ctx) {
    // 生成用户的token
    string token = TokenGenerator();
    redis_->RegisterUserToken(token, std::to_string(ctx.uid_), 50);  // 默认50秒的token存活时间

    // 现在，把token以及服务器地址打包，发送给用户
    ctx.resp_.set(http::field::server, BOOST_BEAST_VERSION_STRING);
    ctx.resp_.set(http::field::content_type, "application/json");
    ctx.resp_.result(http::status::ok);
    ctx.resp_.keep_alive(ctx.req_.keep_alive());
    Json::Value resp_json;
    Json::StreamWriterBuilder writer;
    resp_json["result"] = "ok";
    resp_json["token"] = token;
    resp_json["server_addr"] = ctx.server_addr_;
    resp_json["uid"] = ctx.uid_;
    ctx.resp_.body() = Json::writeString(writer, resp_json);
    ctx.resp_.prepare_payload();
    return true;
}
}  // namespace chatroom::gateway