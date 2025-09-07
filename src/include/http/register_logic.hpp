#ifndef GATEWAY_REGISTER_LOGIC_HEADER
#define GATEWAY_REGISTER_LOGIC_HEADER

#include <boost/beast/http.hpp>
#include <vector>

#include "http/dbm/gateway_dbm.hpp"
#include "http/redis/gateway_redis.hpp"
#include "http/rpc/status_rpc_client.hpp"

// ---
#include "http/common_resp.hpp"
#include <jsoncpp/json/json.h>
#include "utils/snowflake_id.hpp"

namespace chatroom::gateway {
    
namespace http = boost::beast::http;

using Request = boost::beast::http::request<boost::beast::http::string_body>;
using Response = boost::beast::http::response<boost::beast::http::string_body>;
using StringBody = boost::beast::http::string_body;


// 登录步骤的上下文
struct RegisterCtx {
    std::string ip_addr_;
    Request req_;
    Response resp_;
    std::string new_username_;
    std::string new_passcode_;
    uint64_t uid_;
    RegisterCtx(Request &&req) : req_(std::move(req)) {}
};

// 注册步骤的抽象基类
class RegisterStep {
   public:
    RegisterStep() = default;
    virtual ~RegisterStep() noexcept = default;

    // 对于过程的返回值，当返回false时管道处理会被中断，返回true时管道处理会继续进行
    virtual bool Handler(RegisterCtx &req) = 0;
};


// 请求解析部分
class RegReqParser : public RegisterStep {
   public:
    bool Handler(RegisterCtx &ctx) override;
};

// 数据库访问部分
class RegDBAccessor : public RegisterStep {
   public:
    explicit RegDBAccessor(std::shared_ptr<DBM> dbm, uint16_t worker_id) : dbm_(std::move(dbm)), uid_gen_(worker_id, 1577836800000) {}
    bool Handler(RegisterCtx &ctx) override;

   private:
    std::shared_ptr<DBM> dbm_;
    chatroom::UIDGenerator uid_gen_;
};

// 响应生成部分
class RegRespGenerator : public RegisterStep {
  public:
   bool Handler(RegisterCtx &ctx) override;
};

// 对于登录过程的处理过程
class RegisterPipeline {
   public:
    http::message_generator Process(Request &&req);
    void ConstructPipeline(std::vector<std::unique_ptr<RegisterStep>> steps);
    std::vector<std::unique_ptr<RegisterStep>> steps_;
};

void InitRegPipeline(RegisterPipeline &pl, const std::shared_ptr<DBM> &dbm, uint16_t worker_id);

}  // namespace chatroom::gateway

#endif