module simple_types (
    input  wire        clk,
    input  wire [3:0]  a,
    output reg  [3:0]  q,
    output real        r
);
    integer count;
    assign r = 3.14;
    always_ff @(posedge clk) begin
        q <= a;
    end
endmodule
