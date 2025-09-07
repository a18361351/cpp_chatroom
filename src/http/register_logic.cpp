#include "http/register_logic.hpp"

namespace chatroom::gateway {

void RegisterPipeline::ConstructPipeline(std::vector<std::unique_ptr<RegisterStep>> steps) {
    steps_ = std::move(steps);
}

http::message_generator RegisterPipeline::Process(Request &&req) {
    RegisterCtx ctx(std::move(req));
    for (auto &step : steps_) {
        if (!step->Handler(ctx)) {
            break;
        }
    }
    return {std::move(ctx.resp_)};
}
bool RegRespGenerator::Handler(RegisterCtx &ctx) {
    Json::Value resp_json;
    Json::StreamWriterBuilder writer;
    resp_json["result"] = 0;
    resp_json["message"] = "success";

    ctx.resp_.set(http::field::server, BOOST_BEAST_VERSION_STRING);
    ctx.resp_.set(http::field::content_type, "application/json");
    ctx.resp_.result(http::status::ok);
    ctx.resp_.keep_alive(ctx.req_.keep_alive());
    ctx.resp_.body() = Json::writeString(writer, resp_json);
    ctx.resp_.prepare_payload();
    return true;
}
bool RegDBAccessor::Handler(RegisterCtx &ctx) {
    ctx.uid_ = uid_gen_.Generate();
    spdlog::info("Attempt to register a new user {}", ctx.new_username_);
    int db_ret = dbm_->RegisterNew(ctx.new_username_, ctx.new_passcode_, ctx.uid_);
    switch (db_ret) {
        case GATEWAY_SUCCESS:
            // 注册成功
            spdlog::info("User {} registered successfully", ctx.new_username_);
            break;
        case GATEWAY_REG_ALREADY_EXIST:
            spdlog::info("Attempt to register an already existing user {}", ctx.new_username_);
            ctx.resp_ = BadRequest(std::move(ctx.req_), "Username already exists");
            return false;
        case GATEWAY_MYSQL_SERVER_ERROR:
            spdlog::error("Mysql server error when user {} register", ctx.new_username_);
            ctx.resp_ = ServerError(std::move(ctx.req_), "Server error");
            return false;
        case GATEWAY_UNKNOWN_ERROR:
        default:
            spdlog::error("Unknown error when user {} register", ctx.new_username_);
            ctx.resp_ = ServerError(std::move(ctx.req_), "Server error");
            return false;
    }
    return true;
}
bool RegReqParser::Handler(RegisterCtx &ctx) {
    Json::Reader rr;
    Json::Value readed;

    bool ret = rr.parse(ctx.req_.body(), readed, false);
    if (!ret) {
        spdlog::error("Error occured when parsing json");
        ctx.resp_ = BadRequest(std::move(ctx.req_), "Invalid request format");
        return false;
    }
    try {
        ctx.new_username_ = readed["username"].asString();
        ctx.new_passcode_ = readed["passcode"].asString();
    } catch (...) {
        spdlog::error("JSON format doesn't match");
        ctx.resp_ = BadRequest(std::move(ctx.req_), "Invalid request format");
        return false;
    }
    return true;
}
void InitRegPipeline(RegisterPipeline &pl, const std::shared_ptr<DBM> &dbm, uint16_t worker_id) {
    std::vector<std::unique_ptr<RegisterStep>> steps;

    steps.emplace_back(std::make_unique<RegReqParser>());
    steps.emplace_back(std::make_unique<RegDBAccessor>(dbm, worker_id));
    steps.emplace_back(std::make_unique<RegRespGenerator>());

    pl.ConstructPipeline(std::move(steps));
}
}  // namespace chatroom::gateway