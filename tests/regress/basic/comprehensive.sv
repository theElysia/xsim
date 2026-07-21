// 综合测试: 加法器 + Mux + DFF
module comprehensive;
    reg clk;
    reg [3:0] a, b;
    wire [3:0] sum;
    reg [3:0] mux_out;
    reg [3:0] dff_out;

    assign sum = a + b;  // 组合加法

    always_comb begin    // Mux
        if (sum > 4'd5)
            mux_out = sum;
        else
            mux_out = 4'd0;
    end

    always_ff @(posedge clk) begin  // DFF
        dff_out <= sum;
    end

    initial begin
        clk = 0; a = 4'd3; b = 4'd2;  // sum=5
        #1 clk = 1;  // posedge: capture sum=5
        #1 clk = 0;
        a = 4'd7; b = 4'd3;  // sum=10
        #1 clk = 1;  // posedge: capture sum=10
        #1 clk = 0;
        $finish;
    end
endmodule
