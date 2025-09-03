#ifndef HTTP_LOGIN_LOGIC_HEADER
#define HTTP_LOGIN_LOGIC_HEADER

// login_logic.hpp: 解耦登录过程的各个步骤，管道模式+责任链模式+装饰器模式的尝试

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <boost/beast/http.hpp>
#include <vector>

#include "http/dbm/gateway_dbm.hpp"
#include "http/redis/gateway_redis.hpp"
#include "http/rpc/status_rpc_client.hpp"

namespace chatroom::gateway {

namespace http = boost::beast::http;

using Request = boost::beast::http::request<boost::beast::http::string_body>;
using Response = boost::beast::http::response<boost::beast::http::string_body>;
using StringBody = boost::beast::http::string_body;

inline std::string TokenGenerator() {
    // 随机字节序列
    std::vector<unsigned char> token_bytes(24);
    assert(RAND_bytes(token_bytes.data(), token_bytes.size()) == 1);
    // base64
    std::size_t len = 4 * ((token_bytes.size() + 2) / 3);
    std::string token(len, 0);

    EVP_EncodeBlock(reinterpret_cast<unsigned char *>(&token[0]), token_bytes.data(), token_bytes.size());  // NOLINT
    // 转换为URL安全格式
    for (char &c : token) {
        if (c == '+')
            c = '-';
        else if (c == '/')
            c = '_';
    }
    token.erase(remove(token.begin(), token.end(), '='), token.end());
    return token;
}

// 登录步骤的上下文
struct LoginCtx {
    std::string ip_addr_;
    Request req_;
    Response resp_;
    std::string username_;
    std::string passcode_;
    uint64_t uid_;
    std::string server_addr_;
    std::pair<bool, std::optional<std::string>> login_result_;
    LoginCtx(Request &&req) : req_(std::move(req)) {}
};

// 登录步骤的抽象基类
class LoginStep {
   public:
    LoginStep() = default;
    virtual ~LoginStep() noexcept = default;

    // 对于过程的返回值，当返回false时管道处理会被中断，返回true时管道处理会继续进行
    virtual bool Handler(LoginCtx &req) = 0;
};

// 对于登录过程的处理过程
class PipelineProcessor {
   public:
    http::message_generator Process(Request &&req);
    void ConstructPipeline(std::vector<std::unique_ptr<LoginStep>> steps);
    std::vector<std::unique_ptr<LoginStep>> steps_;
};

// 负责解析客户端发送来的请求JSON字段并存储到LoginCtx中
class ReqParser : public LoginStep {
   public:
    bool Handler(LoginCtx &ctx) override;
};

// 验证客户端发送的用户名与密码是否匹配
class Verifier : public LoginStep {
   public:
    explicit Verifier(std::shared_ptr<DBM> dbm) : dbm_(std::move(dbm)) {}
    bool Handler(LoginCtx &ctx) override;

   private:
    std::shared_ptr<DBM> dbm_;
};

// 负责与状态服务器进行RPC通信，获取最低负载的服务器
class Balancer : public LoginStep {
   public:
    explicit Balancer(std::shared_ptr<StatusRPCClient> rpc) : rpc_(std::move(rpc)) {}
    bool Handler(LoginCtx &ctx) override;

   private:
    std::shared_ptr<StatusRPCClient> rpc_;
};

// 负责更新用户的登录状态
class UserStatusUpdater : public LoginStep {
   public:
    explicit UserStatusUpdater(std::shared_ptr<RedisMgr> redis) : redis_(std::move(redis)) {}
    bool Handler(LoginCtx &ctx) override;

   private:
    std::shared_ptr<RedisMgr> redis_;
};

class UserLoginLogic : public LoginStep {
   public:
    explicit UserLoginLogic(std::shared_ptr<RedisMgr> redis) : redis_(std::move(redis)) {}
    bool Handler(LoginCtx &ctx) override;

   private:
    std::shared_ptr<RedisMgr> redis_;
};

// 最终生成响应给客户端
class RespGenerator : public LoginStep {
   public:
    explicit RespGenerator(std::shared_ptr<RedisMgr> redis) : redis_(std::move(redis)) {}
    bool Handler(LoginCtx &ctx) override;

   private:
    std::shared_ptr<RedisMgr> redis_;
};

void InitPipeline(PipelineProcessor &pl, const std::shared_ptr<DBM> &dbm, const std::shared_ptr<StatusRPCClient> &rpc,
                  const std::shared_ptr<RedisMgr> &redis);

}  // namespace chatroom::gateway
#endif