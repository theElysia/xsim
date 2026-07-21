/// 参数化模块测试: 验证 slang 已解析参数
module param_test;
    wire [3:0] y4;
    wire [7:0] y8;

    adder #(.WIDTH(4)) u4 (.a(4'h3), .b(4'h5), .y(y4));
    adder #(.WIDTH(8)) u8 (.a(8'h0F), .b(8'h01), .y(y8));

    initial begin
        #1;
        $display("y4=%h y8=%h", y4, y8);  // 3+5=8, 15+1=16
        $finish;
    end
endmodule

module adder #(parameter WIDTH = 4) (
    input  wire [WIDTH-1:0] a, b,
    output wire [WIDTH-1:0] y
);
    assign y = a + b;
endmodule
