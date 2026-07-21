module counter (
    input  wire       clk,
    input  wire       rst_n,
    output reg  [3:0] q
);
    always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n)
            q <= 4'b0;      // reset
        else
            q <= q + 1'b1;  // counter
    end
endmodule
