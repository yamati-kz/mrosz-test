/*
 * rmw_zenoh 互換のヘルパ（mros-z 内部用）
 *
 * 試作 zenoh_zephyr_litex の zephyr_ws/app/common/{include,src}/rmw_zenoh_compat.*
 * から、std_msgs/msg/String に必要な部分だけを移した。
 * （Twist 関係は #9 で MsgType を増やすときに戻す）
 */
#ifndef MROS_Z_RMW_ZENOH_COMPAT_H_
#define MROS_Z_RMW_ZENOH_COMPAT_H_

#include <stddef.h>
#include <stdint.h>
#include <zenoh-pico.h>

#include <mros_z/mros_z.h>

#define RMW_ZENOH_DOMAIN_ID CONFIG_MROS_Z_DOMAIN_ID

#define RMW_ZENOH_STRING_TYPE_NAME "std_msgs::msg::dds_::String_"
#define RMW_ZENOH_STRING_TYPE_HASH \
  "RIHS01_df668c740482bbd48fb39d76a70dfd4bd59db1288021743503259e948f6b1a18"

#define RMW_ZENOH_SERVICE_QOS_KEY "::,10:,:,:,,"

int64_t rmw_zenoh_now_ns(void);

int rmw_zenoh_zid_to_str(const z_loaned_session_t* session, char* buf,
                         size_t buf_len);

int rmw_zenoh_build_node_liveliness(char* buf, size_t buf_len,
                                    const char* session_zid, int node_id,
                                    const char* node_name);

int rmw_zenoh_build_pub_liveliness(char* buf, size_t buf_len,
                                   const char* session_zid, int node_id,
                                   int pub_id, const char* node_name,
                                   const char* topic, const char* type_name,
                                   const char* type_hash,
                                   const mros_z_qos_t* qos);

int rmw_zenoh_build_sub_liveliness(char* buf, size_t buf_len,
                                   const char* session_zid, int node_id,
                                   int sub_id, const char* node_name,
                                   const char* topic, const char* type_name,
                                   const char* type_hash,
                                   const mros_z_qos_t* qos);

/* Service Server (entity kind SS)。service は "add_two_ints" / "/add_two_ints" のどちらでもよい */
int rmw_zenoh_build_service_liveliness(char* buf, size_t buf_len,
                                       const char* session_zid, int node_id,
                                       int service_id, const char* node_name,
                                       const char* service,
                                       const char* type_name,
                                       const char* type_hash);

/* Service Client (entity kind SC) */
int rmw_zenoh_build_client_liveliness(char* buf, size_t buf_len,
                                      const char* session_zid, int node_id,
                                      int client_id, const char* node_name,
                                      const char* service,
                                      const char* type_name,
                                      const char* type_hash);

/* 同じ名前と型の Service Server の liveliness token に一致する key expression */
int rmw_zenoh_build_service_server_query(char* buf, size_t buf_len,
                                         const char* service,
                                         const char* type_name,
                                         const char* type_hash);

int rmw_zenoh_declare_liveliness_token(const z_loaned_session_t* session,
                                       const char* keyexpr,
                                       z_owned_liveliness_token_t* token);

int rmw_zenoh_serialize_string_payload(z_owned_bytes_t* payload,
                                       const char* text);

int rmw_zenoh_deserialize_string_payload(const z_loaned_bytes_t* payload,
                                         char* buf, size_t buf_len);

int rmw_zenoh_build_attachment(z_owned_bytes_t* attachment, int64_t seq,
                               int64_t timestamp_ns, const uint8_t gid[16]);

void rmw_zenoh_fill_gid(uint8_t gid[16], const z_loaned_session_t* session,
                        uint32_t entity_id);

/* Service の Request の attachment（seq、timestamp、client の GID）を読む */
int rmw_zenoh_parse_attachment(const z_loaned_bytes_t* attachment, int64_t* seq,
                               uint8_t gid[16]);

int rmw_zenoh_make_cdr_encoding(z_owned_encoding_t* encoding);

#endif /* MROS_Z_RMW_ZENOH_COMPAT_H_ */
