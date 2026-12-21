#include <string>
#include <limits>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

GSP_FUNCTION("test.describe", in, out,
             gsp::input_scalar("scalar", gsp::f64).range(0.0, 10.0),
             gsp::input_scalar("wide", gsp::i64).range(
                 std::numeric_limits<int64_t>::max() - 1,
                 std::numeric_limits<int64_t>::max()),
             gsp::input_scalar("seed", gsp::i64).any_value(),
             gsp::input_bool("flag"),
             gsp::input_string("text\"line\\\n").optional(),
             gsp::input_ragged("groups").rows_of("mesh.V").index_of("mesh.V").or_none(-1),
             gsp::input_mesh("mesh").quads(),
             gsp::input("indices", gsp::i32).cols(1).index_of("mesh.V").or_none(-1),
             gsp::input_points("points"),
             gsp::input_vectors("directions"),
             gsp::input_transform("mapping"),
             gsp::output_points("point\"s").rows_of("mesh.V"),
             gsp::output("ratio", gsp::f32).optional().any_value().greater_than(0.0),
             gsp::output_vectors("normals"),
             gsp::output_transform("frame"),
             gsp::output("TT", gsp::i32).cols(3).rows_of("mesh.F").index_of("mesh.F").or_none(-1)) {}

TEST_CASE("describe.exact_schema_order_escaping_and_builtin_input") {
  const support::Result result = support::call("gsp.describe", support::Bytes(16, 0));
  CHECK_EQ(result.status, 0);
  if (result.status != 0) {
    return;
  }
  const gsp::Reader reader(result.bytes.data(), result.bytes.size());
  std::string expected = R"json({"core_version":")json" GSP_CORE_VERSION
                              R"json(","functions":[{"name":"test.describe","inputs":[{"name":"scalar","kind":"scalar","dtype":"f64","cols":[1],"rows":1,"rows_of":null,"index_of":null,"index_none":null,"optional":false,"finite":true},{"name":"flag","kind":"scalar","dtype":"u8","cols":[1],"rows":1,"rows_of":null,"index_of":null,"index_none":null,"optional":false,"finite":false},{"name":"text\"line\\\n","kind":"string","dtype":"u8","cols":[1],"rows":null,"rows_of":null,"index_of":null,"index_none":null,"optional":true,"finite":false},{"name":"groups","kind":"ragged","dtype":"i32","cols":[1],"rows":null,"rows_of":null,"index_of":null,"index_none":null,"optional":false,"finite":false},{"name":"mesh","kind":"mesh","dtype":null,"cols":[4],"rows":null,"rows_of":null,"index_of":null,"index_none":null,"optional":false,"finite":true},{"name":"indices","kind":"array","dtype":"i32","cols":[1],"rows":null,"rows_of":null,"index_of":"mesh.V","index_none":-1,"optional":false,"finite":false}],"outputs":[{"name":"point\"s","kind":"array","dtype":"f64","cols":[3],"rows":null,"rows_of":"mesh.V","index_of":null,"index_none":null,"optional":false,"finite":true},{"name":"ratio","kind":"array","dtype":"f32","cols":[],"rows":null,"rows_of":null,"index_of":null,"index_none":null,"optional":true,"finite":false}]}]})json";
  const auto replace_all = [&expected](std::string_view before, std::string_view after) {
    size_t position = 0;
    while ((position = expected.find(before, position)) != std::string::npos) {
      expected.replace(position, before.size(), after);
      position += after.size();
    }
  };
  replace_all(",\"finite\":true}",
              ",\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":null}");
  replace_all(",\"finite\":false}",
              ",\"finite\":false,\"any_value\":false,\"range\":null,\"geometry\":null}");
  replace_all("\"name\":\"scalar\",\"kind\":\"scalar\",\"dtype\":\"f64\",\"cols\":[1],\"rows\":1,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":null",
              "\"name\":\"scalar\",\"kind\":\"scalar\",\"dtype\":\"f64\",\"cols\":[1],\"rows\":1,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":{\"min\":0,\"max\":10,\"min_exclusive\":false},\"geometry\":null");
  replace_all("\"name\":\"groups\",\"kind\":\"ragged\",\"dtype\":\"i32\",\"cols\":[1],\"rows\":null,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":false,\"any_value\":false,\"range\":null,\"geometry\":null",
              "\"name\":\"groups\",\"kind\":\"ragged\",\"dtype\":\"i32\",\"cols\":[1],\"rows\":null,\"rows_of\":\"mesh.V\",\"index_of\":\"mesh.V\",\"index_none\":-1,\"optional\":false,\"finite\":false,\"any_value\":false,\"range\":null,\"geometry\":null");
  replace_all("\"name\":\"ratio\",\"kind\":\"array\",\"dtype\":\"f32\",\"cols\":[],\"rows\":null,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":true,\"finite\":false,\"any_value\":false,\"range\":null,\"geometry\":null",
              "\"name\":\"ratio\",\"kind\":\"array\",\"dtype\":\"f32\",\"cols\":[],\"rows\":null,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":true,\"finite\":false,\"any_value\":true,\"range\":{\"min\":0,\"max\":null,\"min_exclusive\":true},\"geometry\":null");
  replace_all("\"name\":\"point\\\"s\",\"kind\":\"array\",\"dtype\":\"f64\",\"cols\":[3],\"rows\":null,\"rows_of\":\"mesh.V\",\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":null",
              "\"name\":\"point\\\"s\",\"kind\":\"array\",\"dtype\":\"f64\",\"cols\":[3],\"rows\":null,\"rows_of\":\"mesh.V\",\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":\"points\"");
  const std::string scalar_and_comma =
      "\"name\":\"scalar\",\"kind\":\"scalar\",\"dtype\":\"f64\",\"cols\":[1],\"rows\":1,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":{\"min\":0,\"max\":10,\"min_exclusive\":false},\"geometry\":null},";
  const size_t scalar_position = expected.find(scalar_and_comma);
  CHECK(scalar_position != std::string::npos);
  expected.insert(scalar_position + scalar_and_comma.size(),
                  "{\"name\":\"wide\",\"kind\":\"scalar\",\"dtype\":\"i64\",\"cols\":[1],\"rows\":1,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":false,\"any_value\":false,\"range\":{\"min\":9223372036854775806,\"max\":9223372036854775807,\"min_exclusive\":false},\"geometry\":null},"
                  "{\"name\":\"seed\",\"kind\":\"scalar\",\"dtype\":\"i64\",\"cols\":[1],\"rows\":1,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":false,\"any_value\":true,\"range\":null,\"geometry\":null},");
  const std::string indices =
      "\"name\":\"indices\",\"kind\":\"array\",\"dtype\":\"i32\",\"cols\":[1],\"rows\":null,\"rows_of\":null,\"index_of\":\"mesh.V\",\"index_none\":-1,\"optional\":false,\"finite\":false,\"any_value\":false,\"range\":null,\"geometry\":null}";
  const size_t indices_position = expected.find(indices);
  CHECK(indices_position != std::string::npos);
  expected.insert(indices_position + indices.size(),
                  ",{\"name\":\"points\",\"kind\":\"array\",\"dtype\":\"f64\",\"cols\":[3],\"rows\":null,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":\"points\"},"
                  "{\"name\":\"directions\",\"kind\":\"array\",\"dtype\":\"f64\",\"cols\":[3],\"rows\":null,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":\"vectors\"},"
                  "{\"name\":\"mapping\",\"kind\":\"array\",\"dtype\":\"f64\",\"cols\":[4],\"rows\":4,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":\"transform\"}");
  const std::string ratio =
      "\"name\":\"ratio\",\"kind\":\"array\",\"dtype\":\"f32\",\"cols\":[],\"rows\":null,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":true,\"finite\":false,\"any_value\":true,\"range\":{\"min\":0,\"max\":null,\"min_exclusive\":true},\"geometry\":null}";
  const size_t ratio_position = expected.find(ratio);
  CHECK(ratio_position != std::string::npos);
  expected.insert(ratio_position + ratio.size(),
                  ",{\"name\":\"normals\",\"kind\":\"array\",\"dtype\":\"f64\",\"cols\":[3],\"rows\":null,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":\"vectors\"},"
                  "{\"name\":\"frame\",\"kind\":\"array\",\"dtype\":\"f64\",\"cols\":[4],\"rows\":4,\"rows_of\":null,\"index_of\":null,\"index_none\":null,\"optional\":false,\"finite\":true,\"any_value\":false,\"range\":null,\"geometry\":\"transform\"},"
                  "{\"name\":\"TT\",\"kind\":\"array\",\"dtype\":\"i32\",\"cols\":[3],\"rows\":null,\"rows_of\":\"mesh.F\",\"index_of\":\"mesh.F\",\"index_none\":-1,\"optional\":false,\"finite\":false,\"any_value\":false,\"range\":null,\"geometry\":null}");
  CHECK_EQ(reader.str("json"), expected);
  CHECK_EQ(support::call("gsp.list", support::Bytes(16, 0)).status, 0);
  CHECK_EQ(support::call("gsp.info", support::Bytes(16, 0)).status, 0);
}

int main(int argc, char** argv) {
  return check::run(argc, argv);
}
