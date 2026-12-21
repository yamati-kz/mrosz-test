#include "rmw_zenoh_compat.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>

static uint32_t get_u32_le(const uint8_t* src) {
  return ((uint32_t)src[0]) | ((uint32_t)src[1] << 8) |
         ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
}

static void put_u32_le(uint8_t* dst, uint32_t value) {
  dst[0] = (uint8_t)(value & 0xffU);
  dst[1] = (uint8_t)((value >> 8) & 0xffU);
  dst[2] = (uint8_t)((value >> 16) & 0xffU);
  dst[3] = (uint8_t)((value >> 24) & 0xffU);
}

static void copy_zid_bytes(uint8_t out[16], const z_id_t* id) {
  memcpy(out, id, 16);
}

static int build_liveliness_topic(char* buf, size_t buf_len,
                                  const char* topic) {
  size_t pos = 0;
  const char* cursor = topic;
  if (cursor[0] == '/') {
    ++cursor;
  }

  while (*cursor != '\0') {
    if (pos + 1 >= buf_len) {
      return -ENOMEM;
    }
    buf[pos++] = (*cursor == '/') ? '%' : *cursor;
    ++cursor;
  }

  if (pos + 1 >= buf_len) {
    return -ENOMEM;
  }
  memmove(&buf[1], buf, pos);
  buf[0] = '%';
  buf[pos + 1] = '\0';
  return 0;
}

/*
 * rmw_zenoh の qos_to_keyexpr と同じ形: reliability:durability:history,depth:deadline:lifespan:liveliness
 * rmw_zenoh の既定値（reliable、volatile、keep last）と同じ項目は、空にする。
 */
static void build_qos_key(char* buf, size_t buf_len, const mros_z_qos_t* qos) {
  snprintk(buf, buf_len, "%s:%s:%s,%u:,:,:,,",
           qos->reliability == MROS_Z_BEST_EFFORT ? "2" : "",
           qos->durability == MROS_Z_TRANSIENT_LOCAL ? "1" : "",
           qos->history == MROS_Z_KEEP_ALL ? "2" : "", (unsigned int)qos->depth);
}

int64_t rmw_zenoh_now_ns(void) { return (int64_t)k_uptime_get() * 1000000LL; }

int rmw_zenoh_zid_to_str(const z_loaned_session_t* session, char* buf,
                         size_t buf_len) {
  z_id_t zid = z_info_zid(session);
  z_owned_string_t str;
  if (z_id_to_string(&zid, &str) < 0) {
    return -EIO;
  }

  size_t len = z_string_len(z_loan(str));
  if (len + 1 > buf_len) {
    z_drop(z_move(str));
    return -ENOMEM;
  }

  memcpy(buf, z_string_data(z_loan(str)), len);
  buf[len] = '\0';
  z_drop(z_move(str));
  return 0;
}

int rmw_zenoh_build_node_liveliness(char* buf, size_t buf_len,
                                    const char* session_zid, int node_id,
                                    const char* node_name) {
  int ret =
      snprintk(buf, buf_len, "@ros2_lv/%d/%s/%d/%d/NN/%%/%%/%s",
               RMW_ZENOH_DOMAIN_ID, session_zid, node_id, node_id, node_name);
  return (ret < 0 || (size_t)ret >= buf_len) ? -ENOMEM : 0;
}

int rmw_zenoh_build_pub_liveliness(char* buf, size_t buf_len,
                                   const char* session_zid, int node_id,
                                   int pub_id, const char* node_name,
                                   const char* topic, const char* type_name,
                                   const char* type_hash,
                                   const mros_z_qos_t* qos) {
  char topic_key[128];
  if (build_liveliness_topic(topic_key, sizeof(topic_key), topic) < 0) {
    return -ENOMEM;
  }
  char qos_key[32];
  build_qos_key(qos_key, sizeof(qos_key), qos);

  int ret =
      snprintk(buf, buf_len, "@ros2_lv/%d/%s/%d/%d/MP/%%/%%/%s/%s/%s/%s/%s",
               RMW_ZENOH_DOMAIN_ID, session_zid, node_id, pub_id, node_name,
               topic_key, type_name, type_hash, qos_key);
  return (ret < 0 || (size_t)ret >= buf_len) ? -ENOMEM : 0;
}

int rmw_zenoh_build_sub_liveliness(char* buf, size_t buf_len,
                                   const char* session_zid, int node_id,
                                   int sub_id, const char* node_name,
                                   const char* topic, const char* type_name,
                                   const char* type_hash,
                                   const mros_z_qos_t* qos) {
  char topic_key[128];
  if (build_liveliness_topic(topic_key, sizeof(topic_key), topic) < 0) {
    return -ENOMEM;
  }
  char qos_key[32];
  build_qos_key(qos_key, sizeof(qos_key), qos);

  int ret =
      snprintk(buf, buf_len, "@ros2_lv/%d/%s/%d/%d/MS/%%/%%/%s/%s/%s/%s/%s",
               RMW_ZENOH_DOMAIN_ID, session_zid, node_id, sub_id, node_name,
               topic_key, type_name, type_hash, qos_key);
  return (ret < 0 || (size_t)ret >= buf_len) ? -ENOMEM : 0;
}

int rmw_zenoh_build_service_liveliness(char* buf, size_t buf_len,
                                       const char* session_zid, int node_id,
                                       int service_id, const char* node_name,
                                       const char* service,
                                       const char* type_name,
                                       const char* type_hash) {
  char service_key[128];
  if (build_liveliness_topic(service_key, sizeof(service_key), service) < 0) {
    return -ENOMEM;
  }

  int ret =
      snprintk(buf, buf_len, "@ros2_lv/%d/%s/%d/%d/SS/%%/%%/%s/%s/%s/%s/%s",
               RMW_ZENOH_DOMAIN_ID, session_zid, node_id, service_id, node_name,
               service_key, type_name, type_hash, RMW_ZENOH_SERVICE_QOS_KEY);
  return (ret < 0 || (size_t)ret >= buf_len) ? -ENOMEM : 0;
}

int rmw_zenoh_build_client_liveliness(char* buf, size_t buf_len,
                                      const char* session_zid, int node_id,
                                      int client_id, const char* node_name,
                                      const char* service,
                                      const char* type_name,
                                      const char* type_hash) {
  char service_key[128];
  if (build_liveliness_topic(service_key, sizeof(service_key), service) < 0) {
    return -ENOMEM;
  }

  int ret =
      snprintk(buf, buf_len, "@ros2_lv/%d/%s/%d/%d/SC/%%/%%/%s/%s/%s/%s/%s",
               RMW_ZENOH_DOMAIN_ID, session_zid, node_id, client_id, node_name,
               service_key, type_name, type_hash, RMW_ZENOH_SERVICE_QOS_KEY);
  return (ret < 0 || (size_t)ret >= buf_len) ? -ENOMEM : 0;
}

int rmw_zenoh_build_service_server_query(char* buf, size_t buf_len,
                                         const char* service,
                                         const char* type_name,
                                         const char* type_hash) {
  char service_key[128];
  if (build_liveliness_topic(service_key, sizeof(service_key), service) < 0) {
    return -ENOMEM;
  }

  /* zid/nid/id、enclave/namespace/node、QoS は、何でもよい */
  int ret = snprintk(buf, buf_len, "@ros2_lv/%d/*/*/*/SS/*/*/*/%s/%s/%s/*",
                     RMW_ZENOH_DOMAIN_ID, service_key, type_name, type_hash);
  return (ret < 0 || (size_t)ret >= buf_len) ? -ENOMEM : 0;
}

int rmw_zenoh_declare_liveliness_token(const z_loaned_session_t* session,
                                       const char* keyexpr,
                                       z_owned_liveliness_token_t* token) {
  z_view_keyexpr_t ke;
  z_view_keyexpr_from_str_unchecked(&ke, keyexpr);
  z_liveliness_token_options_t opts;
  z_liveliness_token_options_default(&opts);
  return z_liveliness_declare_token(session, token, z_loan(ke), &opts);
}

int rmw_zenoh_serialize_string_payload(z_owned_bytes_t* payload,
                                       const char* text) {
  size_t text_len = strlen(text);
  size_t ros_len = text_len + 1;
  size_t payload_len = 8 + ros_len;
  uint8_t buf[256];

  if (payload_len > sizeof(buf)) {
    return -ENOMEM;
  }

  buf[0] = 0x00;
  buf[1] = 0x01;
  buf[2] = 0x00;
  buf[3] = 0x00;
  put_u32_le(&buf[4], (uint32_t)ros_len);
  memcpy(&buf[8], text, text_len);
  buf[8 + text_len] = '\0';

  return z_bytes_copy_from_buf(payload, buf, payload_len);
}

int rmw_zenoh_deserialize_string_payload(const z_loaned_bytes_t* payload,
                                         char* buf, size_t buf_len) {
  z_owned_slice_t slice;
  if (z_bytes_to_slice(payload, &slice) < 0) {
    return -EIO;
  }

  const uint8_t* data = z_slice_data(z_loan(slice));
  size_t len = z_slice_len(z_loan(slice));
  if (len < 8 || data[0] != 0x00 || data[1] != 0x01 || data[2] != 0x00 ||
      data[3] != 0x00) {
    z_drop(z_move(slice));
    return -EINVAL;
  }

  uint32_t ros_len = get_u32_le(&data[4]);
  if (8U + ros_len > len || ros_len == 0 || ros_len > buf_len) {
    z_drop(z_move(slice));
    return -EINVAL;
  }

  size_t text_len = ros_len - 1;
  memcpy(buf, &data[8], text_len);
  buf[text_len] = '\0';
  z_drop(z_move(slice));
  return 0;
}

int rmw_zenoh_build_attachment(z_owned_bytes_t* attachment, int64_t seq,
                               int64_t timestamp_ns, const uint8_t gid[16]) {
  ze_owned_serializer_t serializer;
  if (ze_serializer_empty(&serializer) < 0) {
    return -EIO;
  }

  ze_loaned_serializer_t* loaned = z_loan_mut(serializer);
  if (ze_serializer_serialize_int64(loaned, seq) < 0 ||
      ze_serializer_serialize_int64(loaned, timestamp_ns) < 0 ||
      ze_serializer_serialize_buf(loaned, gid, 16) < 0) {
    z_drop(z_move(serializer));
    return -EIO;
  }

  ze_serializer_finish(z_move(serializer), attachment);
  return 0;
}

int rmw_zenoh_parse_attachment(const z_loaned_bytes_t* attachment, int64_t* seq,
                               uint8_t gid[16]) {
  if (attachment == NULL) {
    return -EINVAL;
  }

  ze_deserializer_t deserializer = ze_deserializer_from_bytes(attachment);
  int64_t timestamp_ns;
  z_owned_slice_t slice;
  if (ze_deserializer_deserialize_int64(&deserializer, seq) < 0 ||
      ze_deserializer_deserialize_int64(&deserializer, &timestamp_ns) < 0 ||
      ze_deserializer_deserialize_slice(&deserializer, &slice) < 0) {
    return -EINVAL;
  }

  int ret = 0;
  if (z_slice_len(z_loan(slice)) != 16) {
    ret = -EINVAL;
  } else {
    memcpy(gid, z_slice_data(z_loan(slice)), 16);
  }
  z_drop(z_move(slice));
  return ret;
}

void rmw_zenoh_fill_gid(uint8_t gid[16], const z_loaned_session_t* session,
                        uint32_t entity_id) {
  z_id_t zid = z_info_zid(session);
  copy_zid_bytes(gid, &zid);
  gid[12] = (uint8_t)(entity_id & 0xffU);
  gid[13] = (uint8_t)((entity_id >> 8) & 0xffU);
  gid[14] = (uint8_t)((entity_id >> 16) & 0xffU);
  gid[15] = (uint8_t)((entity_id >> 24) & 0xffU);
}

/*
 * application/cdr は、Zenoh の encoding の番号 7（zenoh-pico の api/encoding.c と同じ）。
 * z_encoding_application_cdr() は、ZENOH_PICO_ENCODING_VALUES（約 60 個の名前の表）を要するので、
 * 番号から直接作る。送信される内容は同じ。
 */
#define RMW_ZENOH_ENCODING_ID_APPLICATION_CDR 7

int rmw_zenoh_make_cdr_encoding(z_owned_encoding_t* encoding) {
  encoding->_val = _z_encoding_wrap(RMW_ZENOH_ENCODING_ID_APPLICATION_CDR, NULL);
  return 0;
}
