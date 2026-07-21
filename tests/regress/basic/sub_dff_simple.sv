/// DFF submodule 简单测试 (单文件)
module sub_dff_simple;
    reg clk;
    reg [7:0] d;
    wire [7:0] q;
    dff_test uut (.clk(clk), .d(d), .q(q));

    initial begin
        clk = 0; d = 8'h0F;
        clk = 1;
        $finish;
    end
endmodule

module dff_test (
    input  wire       clk,
    input  wire [7:0] d,
    output reg  [7:0] q
);
    always_ff @(posedge clk) q <= d;
endmodule
