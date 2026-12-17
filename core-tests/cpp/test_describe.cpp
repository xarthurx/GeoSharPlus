#include <string>

#include "check.h"
#include "gsp/gsp.h"
#include "support.h"

GSP_FUNCTION("test.describe", in, out,
             gsp::input_scalar("scalar", gsp::f64),
             gsp::input_bool("flag"),
             gsp::input_string("text\"line\\\n").optional(),
             gsp::input_ragged("groups"),
             gsp::input_mesh("mesh").triangles(),
             gsp::input("indices", gsp::i32).cols(1).index_of("mesh.V"),
             gsp::output_points("point\"s").rows_of("mesh.V"),
             gsp::output("ratio", gsp::f32).optional().any_value()) {}

TEST_CASE("describe.exact_schema_order_escaping_and_builtin_input") {
  const support::Result result = support::call("gsp.describe", support::Bytes(16, 0));
  CHECK_EQ(result.status, 0);
  const gsp::Reader reader(result.bytes.data(), result.bytes.size());
  const std::string expected = R"json({"core_version":")json" GSP_CORE_VERSION
                              R"json(","functions":[{"name":"test.describe","inputs":[{"name":"scalar","kind":"scalar","dtype":"f64","cols":[1],"rows":1,"rows_of":null,"index_of":null,"optional":false,"finite":true},{"name":"flag","kind":"scalar","dtype":"u8","cols":[1],"rows":1,"rows_of":null,"index_of":null,"optional":false,"finite":false},{"name":"text\"line\\\n","kind":"string","dtype":"u8","cols":[1],"rows":null,"rows_of":null,"index_of":null,"optional":true,"finite":false},{"name":"groups","kind":"ragged","dtype":"i32","cols":[1],"rows":null,"rows_of":null,"index_of":null,"optional":false,"finite":false},{"name":"mesh","kind":"mesh","dtype":null,"cols":[3],"rows":null,"rows_of":null,"index_of":null,"optional":false,"finite":true},{"name":"indices","kind":"array","dtype":"i32","cols":[1],"rows":null,"rows_of":null,"index_of":"mesh.V","optional":false,"finite":false}],"outputs":[{"name":"point\"s","kind":"array","dtype":"f64","cols":[3],"rows":null,"rows_of":"mesh.V","index_of":null,"optional":false,"finite":true},{"name":"ratio","kind":"array","dtype":"f32","cols":[],"rows":null,"rows_of":null,"index_of":null,"optional":true,"finite":false}]}]})json";
  CHECK_EQ(reader.str("json"), expected);
  CHECK_EQ(support::call("gsp.list", support::Bytes(16, 0)).status, 0);
  CHECK_EQ(support::call("gsp.info", support::Bytes(16, 0)).status, 0);
}

int main(int argc, char** argv) {
  return check::run(argc, argv);
}
