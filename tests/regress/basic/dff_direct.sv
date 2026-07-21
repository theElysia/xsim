module dff_direct;
    reg clk;
    reg [7:0] d;
    reg [7:0] q;

    always_ff @(posedge clk) begin
        q <= d;
    end

    initial begin
        clk = 0; d = 8'h0F;
        #1 clk = 1;  // posedge: capture 0x0F
        #1 clk = 0;
        #1 d = 8'h55;
        #1 clk = 1;  // posedge: capture 0x55
        #1 $finish;
    end
endmodule
